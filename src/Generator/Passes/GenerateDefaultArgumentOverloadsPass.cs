using System.Collections.Generic;
using System.Linq;
using CppSharp.AST;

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

                yield return CreateOverload(function, count);
            }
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

                // The overloads generated for the overridden base method are inherited, and
                // calling them dispatches virtually to the override on the native side.
                if (method.IsGeneratedOverride())
                    return false;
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
