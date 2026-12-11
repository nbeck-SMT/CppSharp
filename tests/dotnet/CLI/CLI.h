#include "../Tests.h"

#include "UseTemplateTypeFromIgnoredClassTemplate/Employee.h"
#include "UseTemplateTypeFromIgnoredClassTemplate/EmployeeOrg.h"

#include "NestedEnumInClassTest/ClassWithNestedEnum.h"
#include "NestedEnumInClassTest/NestedEnumConsumer.h"

#include <ostream>
#include <vector>

// Tests for C++ types
struct DLL_API Types
{
    // AttributedType
#ifdef __clang__
#define ATTR __attribute__((stdcall))
#else
#define ATTR
#endif

    // Note: This fails with C# currently due to mangling bugs.
    // Move it back once it's fixed upstream.
    typedef int AttributedFuncType(int, int) ATTR;
    AttributedFuncType AttributedSum;
};

// Tests code generator to not generate a destructor/finalizer pair
// if the destructor of the C++ class is not public.
class DLL_API TestProtectedDestructors
{
    ~TestProtectedDestructors();
};

// Tests the insertion operator (<<) to ToString method pass
class DLL_API Date
{
public:
    Date(int m, int d, int y)
    {
        mo = m; da = d; yr = y;
    }
    // Not picked up by parser yet
    //friend std::ostream& operator<<(std::ostream& os, const Date& dt);
    int mo, da, yr;

    std::string testStdString(std::string s);
};

std::ostream& operator<<(std::ostream& os, const Date& dt)
{
    os << dt.mo << '/' << dt.da << '/' << dt.yr;
    return os;
}

DLL_API void testFreeFunction();

struct CompleteIncompleteStruct;

typedef struct IncompleteStruct IncompleteStruct;

DLL_API IncompleteStruct* createIncompleteStruct();
DLL_API void useIncompleteStruct(IncompleteStruct* a);

class DLL_API TestMappedTypeNonConstRefParam
{
public:
    TestMappedTypeNonConstRefParam(const std::string);
    const TestMappedTypeNonConstRefParam& operator=(const std::string);

    std::string m_str;
};

class DLL_API TestMappedTypeNonConstRefParamConsumer
{
public:
    void ChangePassedMappedTypeNonConstRefParam(TestMappedTypeNonConstRefParam&);
};

class DLL_API VectorPointerGetter
{
public:
    VectorPointerGetter();
    ~VectorPointerGetter();

    std::vector<std::string>* GetVecPtr();

private:
    std::vector<std::string>* vecPtr;
};

// Previously passing multiple constant arrays was generating the same variable name for each array inside the method body.
// This is fixed by using the same generation code in CLIMarshal.VisitArrayType for both when there is a return var name specified and
// for when no return var name is specified.
std::string DLL_API MultipleConstantArraysParamsTestMethod(char arr1[9], char arr2[10]);

// Ensures marshalling arrays is handled correctly for value types used within reference types.
union DLL_API UnionNestedInsideStruct
{
    char szText[10];
};

struct DLL_API StructWithNestedUnion
{
    UnionNestedInsideStruct nestedUnion;
};

std::string DLL_API StructWithNestedUnionTestMethod(StructWithNestedUnion val);

// Ensures marshalling arrays is handled correctly for reference types used within value types.
struct DLL_API StructNestedInsideUnion
{
    char szText[10];
};

union DLL_API UnionWithNestedStruct
{
    StructNestedInsideUnion nestedStruct;
};

std::string DLL_API UnionWithNestedStructTestMethod(UnionWithNestedStruct val);

// Ensures marshalling arrays is handled corectly for arrays of reference types used within value types.
union DLL_API UnionWithNestedStructArray
{
    StructNestedInsideUnion nestedStructs[2];
};

std::string DLL_API UnionWithNestedStructArrayTestMethod(UnionWithNestedStructArray val);

struct TestAliasOFPrimitiveType
{
    typedef void                voi;
    typedef bool                boo;
    typedef char                cha;
    typedef signed char         schar;
    typedef unsigned char       uchar;
    typedef short               sho;
    typedef unsigned short      usho;
    typedef int                 intger;
    typedef unsigned int        uint;
    typedef long                lon;
    typedef unsigned long       ulon;
    typedef long long           llon;
    typedef unsigned long long  ullon;
    typedef float               f32;
    typedef double              f64;

    voi     Func()          { return; }
    boo     Func(boo x)     { return x; }
    cha     Func(cha x)     { return x; }
    schar   Func(schar x)   { return x; }
    uchar   Func(uchar x)   { return x; }
    sho     Func(sho x)     { return x; }
    usho    Func(usho x)    { return x; }
    intger  Func(intger x)  { return x; }
    uint    Func(uint x)    { return x; }
    lon     Func(lon x)     { return x; }
    ulon    Func(ulon x)    { return x; }
    llon    Func(llon x)    { return x; }
    ullon   Func(ullon x)   { return x; }
    f32     Func(f32 x)     { return x; }
    f64     Func(f64 x)     { return x; }

};

class DLL_API TestNullPointerParamTarget
{
};

// A pointer parameter can be null, a reference parameter cannot
class DLL_API TestNullPointerParam
{
public:
    bool IsNull(TestNullPointerParamTarget* target) { return target == nullptr; }
    static bool IsNullStatic(TestNullPointerParamTarget* target) { return target == nullptr; }
    bool TakesReference(TestNullPointerParamTarget& target) { return true; }
};

// Default arguments are generated as overloads omitting the defaulted parameters
enum class DefaultArgumentsEnum { A, B, C };

struct DLL_API DefaultArgumentsValue
{
    DefaultArgumentsValue(int value = 7) : Value(value) {}
    int Value;
};

class DLL_API TestDefaultArguments
{
public:
    TestDefaultArguments(int initial = 3) : initial(initial) {}
    int GetInitial() { return initial; }

    int GetValue(int value = 5) { return value; }
    int Sum(int a, int b = 2, int c = 3) { return a + b + c; }
    DefaultArgumentsEnum GetEnum(DefaultArgumentsEnum e = DefaultArgumentsEnum::C) { return e; }
    bool IsNull(TestNullPointerParamTarget* target = nullptr) { return target == nullptr; }
    int GetFromValue(const DefaultArgumentsValue& value = DefaultArgumentsValue()) { return value.Value; }
    std::string GetString(const std::string& s = "default") { return s; }
    static int StaticValue(int value = 11) { return value; }
    virtual int VirtualValue(int value = 13) { return value; }
    virtual int ChangedDefault(int value = 1) { return value; }
    virtual int OverrideWithoutDefault(int value = 3) { return value; }

private:
    int initial;
};

class DLL_API TestDefaultArgumentsDerived : public TestDefaultArguments
{
public:
    int VirtualValue(int value = 13) override { return value + 100; }
    // C++ takes the default from the static type, so the overloads must too
    int ChangedDefault(int value = 2) override { return value + 100; }
    int OverrideWithoutDefault(int value) override { return value + 100; }
};

DLL_API inline int FreeFunctionDefaultArgument(int a, int b = 4) { return a * b; }

// Overloads for default arguments must not make the native call ambiguous
class DLL_API TestDefaultArgumentsOverloaded
{
public:
    // Calling Same(a) natively is ambiguous, so no Same(int) overload is generated
    int Same(int a, int b = 10) { return a + b; }
    int Same(int a) { return -a; }

    // Different(a) with an int resolves to the first one, so Different(int) is generated
    int Different(int a, int b = 10) { return a + b; }
    int Different(double d) { return -1; }

    // The template needs three arguments, so it does not compete with Observe(event)
    int Observe(int event, int observer = 1) { return event + observer; }

    // A parameterless overload would hide Object::ToString()
    std::string ToString(int precision = 6) { return std::to_string(precision); }

private:
    template <class T> int Observe(int event, T observer, T other) { return -1; }
};

// Lists and fixed-size arrays with null and with null elements
class DLL_API TestNullCollections
{
public:
    int CountNullsInList(std::vector<TestNullPointerParamTarget*> targets)
    {
        int count = 0;
        for (auto target : targets)
            count += target == nullptr ? 1 : 0;
        return count;
    }
    int CountList(std::vector<TestNullPointerParamTarget> targets) { return (int)targets.size(); }
    int SumArray(int values[3]) { return values[0] + values[1] + values[2]; }
};

class DLL_API TestArrayParamOverrideBase
{
public:
    virtual ~TestArrayParamOverrideBase() {}
    virtual int SumValues(int values[2]) { return values[0] + values[1]; }
};

// Array parameters are adjusted to pointers, so this overrides the base method despite the size
class DLL_API TestArrayParamOverrideDerived : public TestArrayParamOverrideBase
{
public:
    int SumValues(int values[3]) override { return values[0] + values[1] + values[2]; }
};

// Fixed-size arrays and references to them
class DLL_API TestFixedArrayParams
{
public:
    // Non-const fixed-size array parameters are copied back to the managed array
    static void Double(const double x[3], double result[3])
    {
        for (int i = 0; i < 3; i++)
            result[i] = x[i] * 2;
    }

    static int FillBuffer(char (&buffer)[4])
    {
        for (int i = 0; i < 3; i++)
            buffer[i] = 'a' + i;
        buffer[3] = '\0';
        return 3;
    }
    static int SumReference(const int (&values)[3]) { return values[0] + values[1] + values[2]; }
};

typedef long long TestUnsizedArrayId;

// Arrays of unknown size
class DLL_API TestUnsizedArrayParams
{
public:
    static double Sum(const double values[], int count)
    {
        double sum = 0;
        for (int i = 0; i < count; i++)
            sum += values[i];
        return sum;
    }
    static void Fill(TestUnsizedArrayId values[], int count)
    {
        for (int i = 0; i < count; i++)
            values[i] = i + 1;
    }
    static int CountClasses(TestNullPointerParamTarget* targets[], int count) { return count; }
    static const char* Names[];
};

typedef long long TestConstTypedefId;

// Qualifiers of typedefs are kept, e.g. in references to pointers to const
class DLL_API TestConstTypedefParams
{
public:
    static int GetIds(TestConstTypedefId const*& ids)
    {
        static const TestConstTypedefId values[] = { 4, 5, 6 };
        ids = values;
        return 3;
    }
};

// Only generated classes can declare the delegates of the C++/CLI generator
class DLL_API TestDelegateInternalClass
{
public:
    void SetCallback(void (*callback)(void*)) {}
};

class DLL_API TestDelegateReuse
{
public:
    void Invoke(void (*callback)(void*), void* data) { callback(data); }
};
