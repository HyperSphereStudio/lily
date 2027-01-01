# Generated from Lily.g4 by ANTLR 4.13.2
from antlr4 import *
if "." in __name__:
    from .LilyParser import LilyParser
else:
    from LilyParser import LilyParser

# This class defines a complete generic visitor for a parse tree produced by LilyParser.

class LilyVisitor(ParseTreeVisitor):

    # Visit a parse tree produced by LilyParser#program.
    def visitProgram(self, ctx:LilyParser.ProgramContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#use.
    def visitUse(self, ctx:LilyParser.UseContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#context.
    def visitContext(self, ctx:LilyParser.ContextContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#kindOfThing.
    def visitKindOfThing(self, ctx:LilyParser.KindOfThingContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#library.
    def visitLibrary(self, ctx:LilyParser.LibraryContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#while.
    def visitWhile(self, ctx:LilyParser.WhileContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#return.
    def visitReturn(self, ctx:LilyParser.ReturnContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#break.
    def visitBreak(self, ctx:LilyParser.BreakContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#continue.
    def visitContinue(self, ctx:LilyParser.ContinueContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#typedName.
    def visitTypedName(self, ctx:LilyParser.TypedNameContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#meaning.
    def visitMeaning(self, ctx:LilyParser.MeaningContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#change.
    def visitChange(self, ctx:LilyParser.ChangeContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#mark.
    def visitMark(self, ctx:LilyParser.MarkContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#where.
    def visitWhere(self, ctx:LilyParser.WhereContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#condition.
    def visitCondition(self, ctx:LilyParser.ConditionContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#value.
    def visitValue(self, ctx:LilyParser.ValueContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#block.
    def visitBlock(self, ctx:LilyParser.BlockContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#head.
    def visitHead(self, ctx:LilyParser.HeadContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#expression.
    def visitExpression(self, ctx:LilyParser.ExpressionContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#handler.
    def visitHandler(self, ctx:LilyParser.HandlerContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#pattern.
    def visitPattern(self, ctx:LilyParser.PatternContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#pipe.
    def visitPipe(self, ctx:LilyParser.PipeContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#logic.
    def visitLogic(self, ctx:LilyParser.LogicContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#comparison.
    def visitComparison(self, ctx:LilyParser.ComparisonContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#compare.
    def visitCompare(self, ctx:LilyParser.CompareContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#range.
    def visitRange(self, ctx:LilyParser.RangeContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#step.
    def visitStep(self, ctx:LilyParser.StepContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#sum.
    def visitSum(self, ctx:LilyParser.SumContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#product.
    def visitProduct(self, ctx:LilyParser.ProductContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#unary.
    def visitUnary(self, ctx:LilyParser.UnaryContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#power.
    def visitPower(self, ctx:LilyParser.PowerContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#quantity.
    def visitQuantity(self, ctx:LilyParser.QuantityContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#postfix.
    def visitPostfix(self, ctx:LilyParser.PostfixContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#call.
    def visitCall(self, ctx:LilyParser.CallContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#each.
    def visitEach(self, ctx:LilyParser.EachContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#index.
    def visitIndex(self, ctx:LilyParser.IndexContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#field.
    def visitField(self, ctx:LilyParser.FieldContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#splicedField.
    def visitSplicedField(self, ctx:LilyParser.SplicedFieldContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#maybe.
    def visitMaybe(self, ctx:LilyParser.MaybeContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#adjoint.
    def visitAdjoint(self, ctx:LilyParser.AdjointContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#arguments.
    def visitArguments(self, ctx:LilyParser.ArgumentsContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#argument.
    def visitArgument(self, ctx:LilyParser.ArgumentContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#operator.
    def visitOperator(self, ctx:LilyParser.OperatorContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#place.
    def visitPlace(self, ctx:LilyParser.PlaceContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#number.
    def visitNumber(self, ctx:LilyParser.NumberContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#text.
    def visitText(self, ctx:LilyParser.TextContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#variable.
    def visitVariable(self, ctx:LilyParser.VariableContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#parentheses.
    def visitParentheses(self, ctx:LilyParser.ParenthesesContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#list.
    def visitList(self, ctx:LilyParser.ListContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#matrix.
    def visitMatrix(self, ctx:LilyParser.MatrixContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#if.
    def visitIf(self, ctx:LilyParser.IfContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#match.
    def visitMatch(self, ctx:LilyParser.MatchContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#for.
    def visitFor(self, ctx:LilyParser.ForContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#forAll.
    def visitForAll(self, ctx:LilyParser.ForAllContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#try.
    def visitTry(self, ctx:LilyParser.TryContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#with.
    def visitWith(self, ctx:LilyParser.WithContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#inContext.
    def visitInContext(self, ctx:LilyParser.InContextContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#contextFact.
    def visitContextFact(self, ctx:LilyParser.ContextFactContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#trusted.
    def visitTrusted(self, ctx:LilyParser.TrustedContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#quote.
    def visitQuote(self, ctx:LilyParser.QuoteContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#splice.
    def visitSplice(self, ctx:LilyParser.SpliceContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#compileTime.
    def visitCompileTime(self, ctx:LilyParser.CompileTimeContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#rowField.
    def visitRowField(self, ctx:LilyParser.RowFieldContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#later.
    def visitLater(self, ctx:LilyParser.LaterContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#rows.
    def visitRows(self, ctx:LilyParser.RowsContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#row.
    def visitRow(self, ctx:LilyParser.RowContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#arm.
    def visitArm(self, ctx:LilyParser.ArmContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#groups.
    def visitGroups(self, ctx:LilyParser.GroupsContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#group.
    def visitGroup(self, ctx:LilyParser.GroupContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#target.
    def visitTarget(self, ctx:LilyParser.TargetContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#name.
    def visitName(self, ctx:LilyParser.NameContext):
        return self.visitChildren(ctx)


    # Visit a parse tree produced by LilyParser#word.
    def visitWord(self, ctx:LilyParser.WordContext):
        return self.visitChildren(ctx)



del LilyParser