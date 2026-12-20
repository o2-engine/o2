#include "o2/stdafx.h"
#include <gtest/gtest.h>
#include "o2/Scripts/ScriptValue.h"
#include "o2/Utils/Serialization/DataValue.h"
#include "o2/Scripts/ScriptEngine.h"
#include "o2/Utils/Math/Vector2.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "TestScriptObject.h"

#if IS_SCRIPTING_SUPPORTED
#include "o2/Scene/Actor.h"
#include "o2/Scene/UI/Widgets/Image.h"
#include "o2/Scene/UI/WidgetLayout.h"
#endif

// Note: ScriptValue.ReelJsStyleGetLayoutSetWidgetLayout lives in
// o2RenderTests (Rendered/ScriptValueWidgetLayoutTest.cpp) — it depends on UI styles
// being loaded so the widget layout returns non-default offsets.

using namespace o2;

#if IS_SCRIPTING_SUPPORTED

namespace
{
    struct LargeNativePayload
    {
        int  value = 0;
        char padding[1024] = {};
    };
}

TEST(ScriptValue, PrimitiveTypes) {
    ScriptValue vInt(42);
    EXPECT_EQ(vInt.GetValue<int>(), 42);
    EXPECT_EQ(vInt.ToNumber(), 42.0f);

    ScriptValue vFloat(3.14f);
    EXPECT_FLOAT_EQ(vFloat.GetValue<float>(), 3.14f);
    EXPECT_FLOAT_EQ(vFloat.ToNumber(), 3.14f);

    ScriptValue vBool(true);
    EXPECT_TRUE(vBool.ToBool());
    EXPECT_TRUE(vBool.GetValue<bool>());

    ScriptValue vStr("hello");
    EXPECT_EQ(vStr.ToString(), "hello");
}

TEST(ScriptValue, Vec2F) {
    Vec2F v(3.0f, 4.0f);
    ScriptValue sv(v);
    Vec2F back = sv.GetValue<Vec2F>();
    EXPECT_FLOAT_EQ(back.x, 3.0f);
    EXPECT_FLOAT_EQ(back.y, 4.0f);
}

TEST(ScriptValue, Vector) {
    Vector<int> arr({0, 1, 2, 3, 4});
    ScriptValue sv(arr);
    EXPECT_TRUE(sv.IsArray());
    EXPECT_EQ(sv.GetLength(), 5);
    EXPECT_EQ(sv.GetElement(2).GetValue<int>(), 2);
}

TEST(ScriptValue, EmptyObject) {
    ScriptValue obj = ScriptValue::EmptyObject();
    EXPECT_TRUE(obj.IsObject());

    obj.SetProperty("a", 5);
    obj.SetProperty("b", "test");
    EXPECT_EQ(obj.GetProperty("a").GetValue<int>(), 5);
    EXPECT_EQ(obj.GetProperty("b").ToString(), "test");
}

TEST(ScriptValue, EmptyArray) {
    ScriptValue arr = ScriptValue::EmptyArray();
    EXPECT_TRUE(arr.IsArray());
    EXPECT_EQ(arr.GetLength(), 0);

    arr.AddElement(ScriptValue(1));
    arr.AddElement(ScriptValue(2));
    arr.SetElement(ScriptValue(99), 0);
    EXPECT_EQ(arr.GetLength(), 2);
    EXPECT_EQ(arr.GetElement(0).GetValue<int>(), 99);
    EXPECT_EQ(arr.GetElement(1).GetValue<int>(), 2);
}

TEST(ScriptValue, GlobalSetGet) {
    o2Scripts.GetGlobal().SetProperty("testNum", 123);
    o2Scripts.GetGlobal().SetProperty("testStr", "global");
    o2Scripts.CollectGarbage();

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("testNum").GetValue<int>(), 123);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("testStr").ToString(), "global");
}

TEST(ScriptValue, Eval) {
    o2Scripts.Eval("var x = 5 + 5;");
    float res = o2Scripts.GetGlobal().GetProperty("x").ToNumber();
    EXPECT_FLOAT_EQ(res, 10.0f);

    ScriptValue evalResult = o2Scripts.Eval("2 * 3");
    EXPECT_FLOAT_EQ(evalResult.ToNumber(), 6.0f);
}

TEST(ScriptValue, FunctionFromCpp) {
    o2Scripts.GetGlobal().SetProperty("add", Function<float(int, float)>([](int a, float b) {
        return a + b;
    }));
    o2Scripts.CollectGarbage();

    ScriptValue addFunc = o2Scripts.GetGlobal().GetProperty("add");
    EXPECT_TRUE(addFunc.IsFunction());
    float result = addFunc.Invoke<float>(10, 2.5f);
    EXPECT_FLOAT_EQ(result, 12.5f);
}

TEST(ScriptValue, FunctionInvokeFromScript) {
    o2Scripts.GetGlobal().SetProperty("myfunc", Function<float(int, float)>([](int a, float b) {
        return a + b + 5.0f;
    }));
    o2Scripts.CollectGarbage();
    o2Scripts.Eval("var r = myfunc(1, 3.2);");

    float r = o2Scripts.GetGlobal().GetProperty("r").ToNumber();
    EXPECT_NEAR(r, 9.2f, 1e-5f);
}

TEST(ScriptValue, Prototype) {
    ScriptValue prot = ScriptValue::EmptyObject();
    prot.SetProperty("a", 42);
    prot.SetProperty("func", Function<void()>([]() {}));

    ScriptValue exm = ScriptValue::EmptyObject();
    exm.SetPrototype(prot);
    o2Scripts.GetGlobal().SetProperty("exm", exm);

    EXPECT_EQ(exm.GetProperty("a").GetValue<int>(), 42);
}

TEST(ScriptValue, ParseAndRun) {
    auto pres = o2Scripts.Parse("var parsed = 100;");
    EXPECT_TRUE(pres.IsOk());
    o2Scripts.Run(pres);

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("parsed").ToNumber(), 100.0f);
}

TEST(ScriptValue, ObjectBinding) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 42;
    obj->name = "test";
    obj->score = 3.14f;

    ScriptValue sv = obj->GetScriptValue();
    EXPECT_TRUE(sv.IsObject());

    o2Scripts.GetGlobal().SetProperty("testObj", sv);
    o2Scripts.CollectGarbage();

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("testObj").GetProperty("value").GetValue<int>(), 42);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("testObj").GetProperty("name").ToString(), "test");
    EXPECT_FLOAT_EQ(o2Scripts.GetGlobal().GetProperty("testObj").GetProperty("score").GetValue<float>(), 3.14f);
}

TEST(ScriptValue, ObjectFieldWriteFromScript) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 10;
    obj->name = "before";

    o2Scripts.GetGlobal().SetProperty("testObj", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("testObj.value = 100; testObj.name = 'after'; testObj.score = 2.5;");

    EXPECT_EQ(obj->value, 100);
    EXPECT_EQ(obj->name, "after");
    EXPECT_FLOAT_EQ(obj->score, 2.5f);
}

TEST(ScriptValue, ObjectMethodCallFromCpp) {
    auto obj = mmake<TestScriptObject>();

    ScriptValue sv = obj->GetScriptValue();
    EXPECT_TRUE(sv.IsObject());

    ScriptValue addFunc = sv.GetProperty("Add");
    EXPECT_TRUE(addFunc.IsFunction());
    int addResult = addFunc.Invoke<int>(sv, 3, 7);
    EXPECT_EQ(addResult, 10);

    ScriptValue concatFunc = sv.GetProperty("Concat");
    EXPECT_TRUE(concatFunc.IsFunction());
    String concatResult = concatFunc.Invoke<String>(sv, String("Hello, "), String("World!"));
    EXPECT_EQ(concatResult, "Hello, World!");

    ScriptValue multiplyFunc = sv.GetProperty("Multiply");
    EXPECT_TRUE(multiplyFunc.IsFunction());
    float multiplyResult = multiplyFunc.Invoke<float>(sv, 3.0f, 4.0f);
    EXPECT_FLOAT_EQ(multiplyResult, 12.0f);
}

TEST(ScriptValue, ConstructFromScript) {
    o2Scripts.Eval("var constructed = new o2.TestScriptObject(42, 'hello');");

    ScriptValue sv = o2Scripts.GetGlobal().GetProperty("constructed");
    EXPECT_TRUE(sv.IsObject());
    EXPECT_EQ(sv.GetProperty("value").GetValue<int>(), 42);
    EXPECT_EQ(sv.GetProperty("name").ToString(), "hello");

    int addRes = sv.GetProperty("Add").Invoke<int>(sv, 1, 2);
    EXPECT_EQ(addRes, 3);
}

TEST(ScriptValue, ObjectMethodCallFromScript) {
    auto obj = mmake<TestScriptObject>();

    o2Scripts.GetGlobal().SetProperty("testObj2", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("var addRes = testObj2.Add(6, 7);");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("addRes").GetValue<int>(), 13);

    o2Scripts.Eval("var concatRes = testObj2.Concat('foo', 'bar');");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("concatRes").ToString(), "foobar");

    o2Scripts.Eval("var mulRes = testObj2.Multiply(2.5, 4.0);");
    EXPECT_FLOAT_EQ(o2Scripts.GetGlobal().GetProperty("mulRes").GetValue<float>(), 10.0f);
}


TEST(ScriptValue, MethodMutatesStateFromScript) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 1;
    obj->name = "old";
    obj->score = 0.0f;

    o2Scripts.GetGlobal().SetProperty("mutObj", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("mutObj.SetAll(99, 'new', 7.5);");
    EXPECT_EQ(obj->value, 99);
    EXPECT_EQ(obj->name, "new");
    EXPECT_FLOAT_EQ(obj->score, 7.5f);

    o2Scripts.Eval("mutObj.AddToScore(2.5);");
    EXPECT_FLOAT_EQ(obj->score, 10.0f);
}

TEST(ScriptValue, MethodReadsStateFromScript) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 21;
    obj->name = "item";

    o2Scripts.GetGlobal().SetProperty("readObj", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("var dv = readObj.GetDoubleValue();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("dv").GetValue<int>(), 42);

    o2Scripts.Eval("var desc = readObj.GetDescription();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("desc").ToString(), "item:21");
}

TEST(ScriptValue, FieldReadFromScript) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 77;
    obj->name = "alpha";
    obj->score = 1.5f;

    o2Scripts.GetGlobal().SetProperty("fieldObj", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("var fv = fieldObj.value; var fn = fieldObj.name; var fs = fieldObj.score;");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("fv").GetValue<int>(), 77);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("fn").ToString(), "alpha");
    EXPECT_FLOAT_EQ(o2Scripts.GetGlobal().GetProperty("fs").GetValue<float>(), 1.5f);
}

TEST(ScriptValue, FieldWriteThenMethodReads) {
    auto obj = mmake<TestScriptObject>();

    o2Scripts.GetGlobal().SetProperty("fmObj", obj->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("fmObj.value = 10; fmObj.name = 'test';");
    EXPECT_EQ(obj->value, 10);
    EXPECT_EQ(obj->name, "test");

    o2Scripts.Eval("var fmDbl = fmObj.GetDoubleValue();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("fmDbl").GetValue<int>(), 20);

    o2Scripts.Eval("var fmDesc = fmObj.GetDescription();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("fmDesc").ToString(), "test:10");
}

TEST(ScriptValue, MultipleInstancesSharePrototype) {
    auto obj1 = mmake<TestScriptObject>();
    obj1->value = 10;
    obj1->name = "first";
    obj1->score = 1.0f;

    auto obj2 = mmake<TestScriptObject>();
    obj2->value = 20;
    obj2->name = "second";
    obj2->score = 2.0f;

    o2Scripts.GetGlobal().SetProperty("inst1", obj1->GetScriptValue());
    o2Scripts.GetGlobal().SetProperty("inst2", obj2->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("var v1 = inst1.value; var v2 = inst2.value;");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("v1").GetValue<int>(), 10);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("v2").GetValue<int>(), 20);

    o2Scripts.Eval("inst1.value = 111; inst2.value = 222;");
    EXPECT_EQ(obj1->value, 111);
    EXPECT_EQ(obj2->value, 222);

    o2Scripts.Eval("var d1 = inst1.GetDoubleValue(); var d2 = inst2.GetDoubleValue();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("d1").GetValue<int>(), 222);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("d2").GetValue<int>(), 444);

    o2Scripts.Eval("inst1.AddToScore(5.0); inst2.AddToScore(10.0);");
    EXPECT_FLOAT_EQ(obj1->score, 6.0f);
    EXPECT_FLOAT_EQ(obj2->score, 12.0f);
}

TEST(ScriptValue, ConstructedObjectFieldsAndMethods) {
    o2Scripts.Eval(
        "var cObj = new o2.TestScriptObject(5, 'built');"
        "cObj.score = 9.9;"
        "var cDbl = cObj.GetDoubleValue();"
        "var cDesc = cObj.GetDescription();"
        "cObj.AddToScore(0.1);"
        "var cScore = cObj.score;"
    );

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("cDbl").GetValue<int>(), 10);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("cDesc").ToString(), "built:5");
    EXPECT_FLOAT_EQ(o2Scripts.GetGlobal().GetProperty("cScore").GetValue<float>(), 10.0f);
}

// JS function invoked from C++; argument is another native object (ScriptValue / engine native pointer).
// Using a scriptable method on the argument checks it is the real binding, not a plain object.
TEST(ScriptValue, ScriptFunctionWithNativeObjectArgument) {
    auto other = mmake<TestScriptObject>();
    other->value = 21;
    other->name = "arg";

    o2Scripts.Eval("function readNativeOther(other) { return other.GetDoubleValue(); }");
    o2Scripts.CollectGarbage();

    ScriptValue fn = o2Scripts.GetGlobal().GetProperty("readNativeOther");
    EXPECT_TRUE(fn.IsFunction());

    ScriptValue otherSv = other->GetScriptValue();
    EXPECT_TRUE(otherSv.IsObject());
    EXPECT_TRUE(otherSv.IsObjectContainer());

    int result = fn.Invoke<int>(ScriptValue(), otherSv);
    EXPECT_EQ(result, 42);

    // Same flow from pure script: pass global holding native container into a function
    o2Scripts.GetGlobal().SetProperty("scriptArgObj", otherSv);
    o2Scripts.CollectGarbage();
    o2Scripts.Eval("function sumWithOther(o) { return o.value + o.GetDoubleValue(); } var scriptPassSum = sumWithOther(scriptArgObj);");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("scriptPassSum").GetValue<int>(), 63);
}

TEST(ScriptValue, NativeMethodTakesNativeObjectFromScript) {
    auto a = mmake<TestScriptObject>();
    a->value = 10;
    a->name = "left";
    auto b = mmake<TestScriptObject>();
    b->value = 32;
    b->name = "right";

    o2Scripts.GetGlobal().SetProperty("sumLeft", a->GetScriptValue());
    o2Scripts.GetGlobal().SetProperty("sumRight", b->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("var sumNativePair = sumLeft.SumValueWith(sumRight);");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("sumNativePair").GetValue<int>(), 42);

    o2Scripts.Eval("var sumNativeRev = sumRight.SumValueWith(sumLeft);");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("sumNativeRev").GetValue<int>(), 42);

    o2Scripts.Eval("var newPair = new o2.TestScriptObject(3, 'x'); var sumConstructed = newPair.SumValueWith(sumLeft);");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("sumConstructed").GetValue<int>(), 13);
}

TEST(ScriptValue, NativeMethodTakesNativeObjectFromCpp) {
    auto a = mmake<TestScriptObject>();
    a->value = 7;
    auto b = mmake<TestScriptObject>();
    b->value = 5;

    ScriptValue svA = a->GetScriptValue();
    ScriptValue sumFn = svA.GetProperty("SumValueWith");
    EXPECT_TRUE(sumFn.IsFunction());

    int r = sumFn.Invoke<int>(svA, b);
    EXPECT_EQ(r, 12);
}

TEST(ScriptValue, NativeStoresRefPassedFromScript) {
    auto host = mmake<TestScriptObject>();
    host->value = 100;
    auto partner = mmake<TestScriptObject>();
    partner->value = 5;

    o2Scripts.GetGlobal().SetProperty("refHost", host->GetScriptValue());
    o2Scripts.GetGlobal().SetProperty("refPartner", partner->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval("refHost.SetLinkedPartner(refPartner); var sumLinked = refHost.SumWithLinkedPartner();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("sumLinked").GetValue<int>(), 105);

    partner->value = 10;
    o2Scripts.Eval("var sumLinked2 = refHost.SumWithLinkedPartner();");
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("sumLinked2").GetValue<int>(), 110);
}

// Mirrors Assets/Scripts/Reel.js CreateImages loop body: AssetRefImageAsset, new Image, imageAsset, SetParent(Actor).
TEST(ScriptValue, ReelJsStyleImageWidgetCreateAndParent) {
    auto container = mmake<Actor>();
    o2Scripts.GetGlobal().SetProperty("reelImagesContainer", container->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval(
        "var rotatingImage = { info: { regularImage: new o2.AssetRefImageAsset() }, image: null };"
        "var imageAsset = rotatingImage.info.regularImage;"
        "var img = new o2.Image();"
        "img.imageAsset = imageAsset;"
        "img.SetParent(reelImagesContainer, false);"
        "rotatingImage.image = img;"
    );

    EXPECT_EQ(container->GetChildren().Count(), 1);
    Ref<Image> imageChild = DynamicCast<Image>(container->GetChildren()[0]);
    EXPECT_TRUE(imageChild);
    EXPECT_EQ(imageChild->GetParent().Lock(), container);
}

TEST(ScriptValue, GetTransformReturnsLiveNativeObject) {
    auto image = mmake<Image>();
    o2Scripts.GetGlobal().SetProperty("liveTransformImage", image->GetScriptValue());
    o2Scripts.CollectGarbage();

    o2Scripts.Eval(
        "liveTransformImage.GetTransform().SetPivotX(0.25);"
        "liveTransformImage.GetTransform().SetPivotY(0.75);"
    );

    auto pivot = image.Get()->o2::Actor::GetTransform()->GetPivot();
    EXPECT_FLOAT_EQ(pivot.x, 0.25f);
    EXPECT_FLOAT_EQ(pivot.y, 0.75f);
}

// ScriptValue.ReelJsStyleGetLayoutSetWidgetLayout — see Rendered/ScriptValueWidgetLayoutTest.cpp.

TEST(ScriptValue, LargeOwnedContainerFallback) {
    LargeNativePayload payload;
    payload.value = 77;
    payload.padding[0] = 'A';
    payload.padding[std::size(payload.padding) - 1] = 'Z';

    ScriptValue value(payload);
    LargeNativePayload restored = value.GetValue<LargeNativePayload>();

    EXPECT_EQ(restored.value, 77);
    EXPECT_EQ(restored.padding[0], 'A');
    EXPECT_EQ(restored.padding[std::size(restored.padding) - 1], 'Z');
}

TEST(ScriptValue, NativeContainerPoolStressAndGarbageCollection) {
    const int objectsCount = 512;

    Vector<Ref<TestScriptObject>> objects;
    ScriptValue values = ScriptValue::EmptyArray();

    for (int i = 0; i < objectsCount; i++) {
        auto object = mmake<TestScriptObject>();
        object->value = i;
        object->score = (float)i*0.5f;
        objects.Add(object);

        values.AddElement(object->GetScriptValue());
        values.AddElement(ScriptValue(Function<int(int)>([base = i](int arg) {
            return base + arg;
        })));
    }

    o2Scripts.GetGlobal().SetProperty("pooledStressValues", values);
    o2Scripts.CollectGarbage();

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("pooledStressValues").GetElement(0).GetProperty("value").GetValue<int>(), 0);
    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("pooledStressValues").GetElement(1).Invoke<int>(5), 5);

    o2Scripts.Eval(
        "var pooledStressSum = 0;"
        "for (var i = 0; i < pooledStressValues.length; i += 2)"
        "    pooledStressSum += pooledStressValues[i].value;"
    );

    EXPECT_EQ(o2Scripts.GetGlobal().GetProperty("pooledStressSum").GetValue<int>(), objectsCount*(objectsCount - 1)/2);

    o2Scripts.GetGlobal().RemoveProperty(ScriptValue("pooledStressValues"));
    o2Scripts.GetGlobal().RemoveProperty(ScriptValue("pooledStressSum"));

    values = ScriptValue();
    objects.Clear();

    for (int i = 0; i < 5; i++)
        o2Scripts.CollectGarbage();

    SUCCEED();
}

TEST(ScriptValue, MoveConstructor) {
    ScriptValue original(42);
    EXPECT_EQ(original.GetValue<int>(), 42);

    ScriptValue moved(std::move(original));
    EXPECT_EQ(moved.GetValue<int>(), 42);
    EXPECT_TRUE(original.IsUndefined());
}

TEST(ScriptValue, MoveAssignment) {
    ScriptValue a(100);
    ScriptValue b("hello");

    a = std::move(b);
    EXPECT_EQ(a.ToString(), "hello");
    EXPECT_TRUE(b.IsUndefined());

    ScriptValue obj = ScriptValue::EmptyObject();
    obj.SetProperty("key", ScriptValue(7));
    ScriptValue target;
    target = std::move(obj);
    EXPECT_TRUE(target.IsObject());
    EXPECT_EQ(target.GetProperty("key").GetValue<int>(), 7);
    EXPECT_TRUE(obj.IsUndefined());
}

TEST(ScriptValue, MoveDoesNotAcquire) {
    ScriptValue arr = ScriptValue::EmptyArray();
    arr.AddElement(ScriptValue(1));
    arr.AddElement(ScriptValue(2));

    ScriptValue moved = std::move(arr);
    EXPECT_TRUE(moved.IsArray());
    EXPECT_EQ(moved.GetLength(), 2);
    EXPECT_EQ(moved.GetElement(0).GetValue<int>(), 1);
}

TEST(ScriptValue, MapConverterRoundTrip) {
    Map<String, int> original;
    original["alpha"] = 1;
    original["beta"] = 2;
    original["gamma"] = 3;

    ScriptValue sv(original);
    EXPECT_TRUE(sv.IsObject());

    Map<String, int> restored = sv.GetValue<Map<String, int>>();
    EXPECT_EQ(restored.Count(), 3);
    EXPECT_EQ(restored["alpha"], 1);
    EXPECT_EQ(restored["beta"], 2);
    EXPECT_EQ(restored["gamma"], 3);
}

TEST(ScriptValue, MapConverterEmpty) {
    Map<String, float> empty;
    ScriptValue sv(empty);
    EXPECT_TRUE(sv.IsObject());

    Map<String, float> restored = sv.GetValue<Map<String, float>>();
    EXPECT_EQ(restored.Count(), 0);
}

TEST(ScriptValue, EnumRoundTrip) {
    ScriptValue sv(ScriptValue::ValueType::Object);
    EXPECT_EQ(sv.GetValueType(), ScriptValue::ValueType::String);
    EXPECT_EQ(sv.ToString(), "Object");

    auto restored = sv.GetValue<ScriptValue::ValueType>();
    EXPECT_EQ(restored, ScriptValue::ValueType::Object);
}

TEST(ScriptValue, EnumFromNumber) {
    ScriptValue sv((int)ScriptValue::ValueType::Bool);
    auto restored = sv.GetValue<ScriptValue::ValueType>();
    EXPECT_EQ(restored, ScriptValue::ValueType::Bool);
}

TEST(ScriptValue, UInt64LargeValue) {
    UInt64 large = 4294967296ULL;
    ScriptValue sv(large);
    UInt64 back = sv.GetValue<UInt64>();
    EXPECT_EQ(back, large);
}

TEST(ScriptValue, EmptyStringRoundTrip) {
    ScriptValue sv(String(""));
    EXPECT_EQ(sv.GetValueType(), ScriptValue::ValueType::String);
    EXPECT_EQ(sv.ToString(), "");
    EXPECT_EQ(sv.GetValue<String>(), "");
}

TEST(ScriptValue, RemoveProperty) {
    ScriptValue obj = ScriptValue::EmptyObject();
    obj.SetProperty("a", ScriptValue(1));
    obj.SetProperty("b", ScriptValue(2));
    EXPECT_EQ(obj.GetProperty("a").GetValue<int>(), 1);

    obj.RemoveProperty(ScriptValue("a"));
    EXPECT_TRUE(obj.GetProperty("a").IsUndefined());
    EXPECT_EQ(obj.GetProperty("b").GetValue<int>(), 2);
}

TEST(ScriptValue, RemoveElement) {
    ScriptValue arr = ScriptValue::EmptyArray();
    arr.AddElement(ScriptValue(10));
    arr.AddElement(ScriptValue(20));
    arr.AddElement(ScriptValue(30));
    EXPECT_EQ(arr.GetLength(), 3);

    arr.RemoveElement(1);
    EXPECT_EQ(arr.GetElement(0).GetValue<int>(), 10);
    EXPECT_EQ(arr.GetElement(2).GetValue<int>(), 30);
}

TEST(ScriptValue, CopyDeepClonesArray) {
    ScriptValue arr = ScriptValue::EmptyArray();
    arr.AddElement(ScriptValue(1));
    arr.AddElement(ScriptValue(2));

    ScriptValue copied = arr.Copy();
    EXPECT_TRUE(copied.IsArray());
    EXPECT_EQ(copied.GetLength(), 2);
    EXPECT_EQ(copied.GetElement(0).GetValue<int>(), 1);

    copied.SetElement(ScriptValue(99), 0);
    EXPECT_EQ(arr.GetElement(0).GetValue<int>(), 1);
    EXPECT_EQ(copied.GetElement(0).GetValue<int>(), 99);
}

TEST(ScriptValue, CopyDeepClonesObject) {
    ScriptValue obj = ScriptValue::EmptyObject();
    obj.SetProperty("x", ScriptValue(10));

    ScriptValue copied = obj.Copy();
    EXPECT_TRUE(copied.IsObject());
    EXPECT_EQ(copied.GetProperty("x").GetValue<int>(), 10);

    copied.SetProperty("x", ScriptValue(99));
    EXPECT_EQ(obj.GetProperty("x").GetValue<int>(), 10);
    EXPECT_EQ(copied.GetProperty("x").GetValue<int>(), 99);
}

TEST(ScriptValue, ExplicitCast) {
    ScriptValue sv(42);
    int val = static_cast<int>(sv);
    EXPECT_EQ(val, 42);

    ScriptValue svStr("test");
    String str = static_cast<String>(svStr);
    EXPECT_EQ(str, "test");
}

TEST(ScriptValue, DumpPrimitives) {
    EXPECT_EQ(ScriptValue(42).Dump(), "42");
    EXPECT_EQ(ScriptValue(true).Dump(), "true");
    EXPECT_EQ(ScriptValue(false).Dump(), "false");
    EXPECT_EQ(ScriptValue("hello").Dump(), "hello");
    EXPECT_EQ(ScriptValue().Dump(), "Undefined");
}

// Script component fields go through DataValue in scenes: an empty list must stay a list
TEST(ScriptValue, EmptyArrayRoundTripsThroughDataValue) {
    ScriptValue source = o2Scripts.Eval("({ levels: [], nested: { cells: [] }, filled: [1, 2] })");

    DataDocument data;
    data.Set(source);
    ASSERT_TRUE(data.FindMember("levels"));
    EXPECT_TRUE(data["levels"].IsArray());
    EXPECT_TRUE(data["nested"]["cells"].IsArray());

    ScriptValue restored;
    data.Get(restored);
    o2Scripts.GetGlobal().SetProperty("dataRoundTrip_restored", restored);
    EXPECT_TRUE(o2Scripts.Eval("Array.isArray(dataRoundTrip_restored.levels) && dataRoundTrip_restored.levels.length == 0").GetValue<bool>());
    EXPECT_TRUE(o2Scripts.Eval("Array.isArray(dataRoundTrip_restored.nested.cells)").GetValue<bool>());
    EXPECT_EQ(o2Scripts.Eval("dataRoundTrip_restored.filled.length").GetValue<int>(), 2);
}

// Reading a list into a value that already holds one replaces it instead of appending
TEST(ScriptValue, ArrayReadReplacesExistingArray) {
    DataDocument data;
    data.SetArray();
    data.AddElement().Set(7.0f);

    ScriptValue value = o2Scripts.Eval("[1, 2, 3]");
    data.Get(value);
    EXPECT_EQ(value.GetLength(), 1);
    EXPECT_FLOAT_EQ(value.GetElement(0).ToNumber(), 7.0f);
}

// A global object is called in place by its path; scripts don't hold it, and null takes it away
TEST(ScriptValue, GlobalObjectIsCalledInPlaceAndNotHeld) {
    auto obj = mmake<TestScriptObject>();
    auto references = obj->GetStrongReferencesCount();

    o2Scripts.SetGlobalObject("globalObjectTest.services.Thing", obj.Get());
    EXPECT_EQ(obj->GetStrongReferencesCount(), references);

    EXPECT_EQ(o2Scripts.Eval("globalObjectTest.services.Thing.Add(2, 3)").GetValue<int>(), 5);
    o2Scripts.Eval("globalObjectTest.services.Thing.SetAll(7, 'seven', 2)");
    EXPECT_EQ(obj->value, 7);
    EXPECT_EQ(obj->name, "seven");
    EXPECT_EQ(o2Scripts.Eval("globalObjectTest.services.Thing.value").GetValue<int>(), 7);

    o2Scripts.CollectGarbage();
    EXPECT_EQ(obj->GetStrongReferencesCount(), references);

    o2Scripts.SetGlobalObject<TestScriptObject>("globalObjectTest.services.Thing", nullptr);
    EXPECT_TRUE(o2Scripts.Eval("globalObjectTest.services.Thing === undefined").GetValue<bool>());
}

// JSON-like data goes to scripts as plain objects and arrays, and comes back
TEST(ScriptValue, DataDocumentGoesToScriptsAndBack) {
    DataDocument data;
    data["name"].Set(String("packs"));
    data["count"].Set(3);
    data["list"].SetArray();
    data["list"].AddElement().Set(true);
    data["list"].AddElement().Set(String("x"));

    o2Scripts.GetGlobal().SetProperty("dataDocumentTest_value", ScriptValue(data));
    EXPECT_EQ(o2Scripts.Eval("dataDocumentTest_value.name + dataDocumentTest_value.count").ToString(), "packs3");
    EXPECT_TRUE(o2Scripts.Eval("Array.isArray(dataDocumentTest_value.list) && dataDocumentTest_value.list[1] === 'x'").GetValue<bool>());

    DataDocument back = o2Scripts.Eval("({ a: 1, nested: { b: [true, 'y'] } })").GetValue<DataDocument>();
    EXPECT_EQ((int)back["a"], 1);
    ASSERT_TRUE(back["nested"]["b"].IsArray());
    EXPECT_EQ(back["nested"]["b"].GetElementsCount(), 2);
}

// Every call of a method with JSON-like result makes a new script object and leaves the other values alone
TEST(ScriptValue, DataDocumentResultsOfRepeatedCallsAreIndependent) {
    auto obj = mmake<TestScriptObject>();
    obj->value = 4;
    obj->name = "four";

    o2Scripts.SetGlobalObject("repeatedDataTest.thing", obj.Get());
    EXPECT_TRUE(o2Scripts.Eval("var repeatedDataTest_all = [];"
                               "for (var i = 0; i < 50; i++) repeatedDataTest_all.push(repeatedDataTest.thing.GetInfo());"
                               "repeatedDataTest_all.every(function(x) { return x.value == 4 && x.name == 'four'; }) &&"
                               "repeatedDataTest.thing.GetInfo().value == 4 && repeatedDataTest.thing.GetInfo().name == 'four' &&"
                               "repeatedDataTest.thing.Add(1, 2) == 3").GetValue<bool>());

    o2Scripts.SetGlobalObject<TestScriptObject>("repeatedDataTest.thing", nullptr);
}

// A callback the script left out reaches C++ as an empty function, not as a call of undefined
TEST(ScriptValue, MissingCallbackIsAnEmptyFunction) {
    auto missing = ScriptValue().GetValue<Function<void(bool)>>();
    EXPECT_FALSE((bool)missing);

    bool called = false;
    o2Scripts.GetGlobal().SetProperty("missingCallbackTest_flag", ScriptValue(false));
    auto given = o2Scripts.Eval("(function(ok) { missingCallbackTest_flag = ok; })").GetValue<Function<void(bool)>>();
    ASSERT_TRUE((bool)given);
    given(true);
    called = o2Scripts.GetGlobal().GetProperty("missingCallbackTest_flag").GetValue<bool>();
    EXPECT_TRUE(called);
}

// A secondary base's own secondary bases reach the derived prototype whatever order the types
// registered in (ParticlesEmitterComponent -> ParticlesEmitter -> IAnimation)
TEST(ScriptValue, SecondaryBasesChainRegardlessOfRegistrationOrder) {
    ScriptValue animation = ScriptValue::EmptyObject();
    animation.SetProperty("RewindAndPlay", Function<int()>([]() { return 7; }));
    ScriptValue emitter = ScriptValue::EmptyObject();
    ScriptValue component = ScriptValue::EmptyObject();

    ScriptPrototypesRegistry::AddSecondaryBase(component, emitter);
    ScriptPrototypesRegistry::AddSecondaryBase(emitter, animation);
    ScriptPrototypesRegistry::ApplySecondaryBases();

    ASSERT_EQ(component.GetProperty("RewindAndPlay").GetValueType(), ScriptValue::ValueType::Function);
    EXPECT_EQ(component.GetProperty("RewindAndPlay").Invoke<int>(), 7);
}

#else

TEST(ScriptValue, ScriptingDisabled) {
    SUCCEED() << "Scripting is disabled in this build";
}

#endif // IS_SCRIPTING_SUPPORTED
