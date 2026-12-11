using System.Collections.Generic;
using System.Linq;
using CppSharp.AST;
using CppSharp.AST.Extensions;

namespace CppSharp.Passes
{
    /// <summary>
    /// Generates an overload for each trailing parameter with a default argument,
    /// omitting that parameter and all parameters after it.
    /// <para>
    /// Used by generators whose target language cannot express C++ default arguments
    /// (C++/CLI forbids default arguments on members of managed types). The generated
    /// overloads call the native function without the omitted arguments, so the C++
    /// compiler fills in the original default values and no translation of the default
    /// argument expressions is needed.
    /// </para>
    /// </summary>
    public class GenerateDefaultArgumentOverloadsPass : TranslationUnitPass
    {
        public override bool VisitTranslationUnit(TranslationUnit unit)
        {
            if (!unit.IsGenerated)
                return false;

            return base.VisitTranslationUnit(unit);
        }

        public override bool VisitDeclarationContext(DeclarationContext context)
        {
            if (!base.VisitDeclarationContext(context))
                return false;

            var functions = context.Functions.ToList();
            var functionOverloads = functions.SelectMany(f => CreateOverloads(f, functions)).ToList();
            context.Declarations.AddRange(functionOverloads);

            if (context is Class @class)
            {
                var methods = @class.Methods.ToList();
                var methodOverloads = methods.SelectMany(m => CreateOverloads(m, methods)).ToList();
                @class.Methods.AddRange(methodOverloads.Cast<Method>());
            }

            return true;
        }

        private static IEnumerable<Function> CreateOverloads(Function function,
            IEnumerable<Function> existingFunctions)
        {
            if (!ShouldGenerateOverloads(function))
                yield break;

            var firstOptional = function.Parameters.FindIndex(p => p.HasDefaultValue);
            if (function is Method method && method.Conversion != MethodConversionKind.None)
                // The first parameter of a function converted to a method is the instance.
                firstOptional = System.Math.Max(firstOptional, 1);

            // Shortest overload first, to keep a natural order in the generated code.
            for (var count = firstOptional; count < function.Parameters.Count; count++)
            {
                // C++ only allows trailing default arguments, but be defensive.
                if (function.Parameters.Skip(count).Any(p => !p.HasDefaultValue))
                    continue;

                if (existingFunctions.Any(f => f != function && f.IsGenerated &&
                    f.Name == function.Name && HasSameParameters(f, function, count)))
                    continue;

                if (IsNativeCallAmbiguous(function, count))
                    continue;

                if (HidesObjectMember(function, count))
                    continue;

                yield return CreateOverload(function, count);
            }
        }

        private static readonly HashSet<string> parameterlessObjectMembers =
            new HashSet<string> { "ToString", "GetHashCode", "GetType" };

        /// <summary>
        /// Checks whether the overload would take the signature of a System.Object member,
        /// e.g. ToString() for vtkVariant::ToString(int formatting = DEFAULT_FORMATTING,
        /// int precision = 6): it would hide or clash with the member every managed object has.
        /// </summary>
        private static bool HidesObjectMember(Function function, int count)
        {
            var managedCount = function is Method { Conversion: MethodConversionKind.FunctionToInstanceMethod }
                ? count - 1 : count;
            return managedCount == 0 && parameterlessObjectMembers.Contains(function.Name);
        }

        /// <summary>
        /// Checks whether calling the native function with only its first
        /// <paramref name="count"/> arguments could resolve to another native overload.
        /// The overload passes arguments of exactly its own parameter types, so it is
        /// an exact match and only another overload taking the same types (ignoring
        /// references and const) can tie with it, or win, in C++ overload resolution.
        /// Ignored overloads are included: they are still visible to the C++ compiler.
        /// </summary>
        private static bool IsNativeCallAmbiguous(Function function, int count)
        {
            var nativeNamespace = function.OriginalNamespace ?? function.Namespace;

            var siblings = NativeFunctions(function.Namespace)
                .Concat(NativeFunctions(nativeNamespace))
                .Distinct()
                .Where(f => f != function && f.SynthKind == FunctionSynthKind.None &&
                    f.OriginalName == function.OriginalName &&
                    (f.OriginalNamespace ?? f.Namespace) == nativeNamespace);

            if (siblings.Any(sibling => CanTakeSameArguments(function, count, sibling)))
                return true;

            // Function templates of the same name, e.g. the vtkObject::AddObserver templates
            // taking a member function pointer, compete only if they take that many arguments.
            foreach (var template in nativeNamespace.Templates.OfType<FunctionTemplate>()
                .Where(t => t.OriginalName == function.OriginalName))
            {
                // Without the templated declaration nothing is known about its parameters.
                if (template.TemplatedFunction == null ||
                    CanTakeSameArguments(function, count, template.TemplatedFunction))
                    return true;
            }

            return false;
        }

        /// <summary>
        /// Checks whether <paramref name="other"/> accepts <paramref name="count"/> arguments
        /// of the types of the first parameters of <paramref name="function"/> as an exact
        /// match. Parameters of a template type match any argument.
        /// </summary>
        private static bool CanTakeSameArguments(Function function, int count, Function other)
        {
            var parameters = other.Parameters
                .Where(p => p.Kind != ParameterKind.IndirectReturnType).ToList();
            var isPack = parameters.Any(p => p.Type.Desugar() is PackExpansionType);
            var required = parameters.Count(p => !p.HasDefaultValue &&
                !(p.Type.Desugar() is PackExpansionType));
            if (count < required || (count > parameters.Count && !other.IsVariadic && !isPack))
                return false;

            for (var i = 0; i < count && i < parameters.Count; i++)
            {
                var type = parameters[i].Type;
                if (type.IsDependent || type.Desugar() is PackExpansionType)
                    continue;

                if (!IsSameNativeType(function.Parameters[i].Type, type))
                    return false;
            }

            return true;
        }

        private static IEnumerable<Function> NativeFunctions(DeclarationContext context)
        {
            if (context == null)
                return Enumerable.Empty<Function>();

            var functions = context.Functions;
            return context is Class @class ? functions.Concat(@class.Methods) : functions;
        }

        private static bool IsSameNativeType(Type type, Type other)
        {
            type = type.Desugar();
            other = other.Desugar();

            // A reference binds to an argument of the referenced type as an exact match.
            if (type is PointerType { IsReference: true } reference)
                return IsSameNativeType(reference.Pointee, other);
            if (other is PointerType { IsReference: true } otherReference)
                return IsSameNativeType(type, otherReference.Pointee);

            // Adding const to the pointee is a qualification adjustment, also an exact match.
            if (type is PointerType pointer && other is PointerType otherPointer)
                return IsSameNativeType(pointer.Pointee, otherPointer.Pointee);

            return type.Equals(other);
        }

        private static bool ShouldGenerateOverloads(Function function)
        {
            if (!function.IsGenerated || function.Ignore || function.IsOperator ||
                function.IsDependent || function.IsVariadic ||
                function.SynthKind != FunctionSynthKind.None ||
                !function.Parameters.Any(p => p.HasDefaultValue))
                return false;

            if (function is Method method)
            {
                if (method.IsDestructor || method.IsCopyConstructor || method.IsMoveConstructor ||
                    method.OperatorKind == CXXOperatorKind.Conversion ||
                    method.OperatorKind == CXXOperatorKind.ExplicitConversion)
                    return false;

                // Overrides get their own overloads: C++ takes default arguments from the
                // static type, and an override may declare different ones than the base,
                // e.g. vtkDataSetAttributes::CopyAllOn(int ctype = ALLCOPY) overriding
                // vtkFieldData::CopyAllOn(int unused = 0). An override without defaults of
                // its own has none here and keeps using the base's overloads, as in C++.
            }

            return true;
        }

        private static bool HasSameParameters(Function function, Function other, int count)
        {
            if (function.Parameters.Count != count)
                return false;

            for (var i = 0; i < count; i++)
                if (!function.Parameters[i].QualifiedType.Equals(other.Parameters[i].QualifiedType))
                    return false;

            return true;
        }

        private static Function CreateOverload(Function function, int parameterCount)
        {
            Function overload;
            if (function is Method method)
            {
                overload = new Method(method)
                {
                    IsVirtual = false,
                    IsOverride = false,
                    IsPure = false,
                    IsFinal = false
                };
                // The overload is a new, non-virtual method, even next to an override.
                ((Method)overload).OverriddenMethods.Clear();
            }
            else
            {
                overload = new Function(function);
            }

            overload.OriginalFunction = function;
            overload.SynthKind = FunctionSynthKind.DefaultValueOverload;
            overload.Parameters.RemoveRange(parameterCount,
                overload.Parameters.Count - parameterCount);

            return overload;
        }
    }
}
