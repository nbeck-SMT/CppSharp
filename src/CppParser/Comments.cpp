/************************************************************************
 *
 * CppSharp
 * Licensed under the simplified BSD license. All rights reserved.
 *
 ************************************************************************/

#include "Parser.h"

#include <clang/AST/Comment.h>
#include <clang/AST/ASTContext.h>
#include <clang/AST/RawCommentList.h>

using namespace CppSharp::CppParser;
using namespace CppSharp::CppParser::AST;

//-----------------------------------//

static RawCommentKind
ConvertRawCommentKind(clang::RawComment::CommentKind Kind)
{
    using clang::RawComment;

    switch (Kind)
    {
        case RawComment::RCK_Invalid: return RawCommentKind::Invalid;
        case RawComment::RCK_OrdinaryBCPL: return RawCommentKind::OrdinaryBCPL;
        case RawComment::RCK_OrdinaryC: return RawCommentKind::OrdinaryC;
        case RawComment::RCK_BCPLSlash: return RawCommentKind::BCPLSlash;
        case RawComment::RCK_BCPLExcl: return RawCommentKind::BCPLExcl;
        case RawComment::RCK_JavaDoc: return RawCommentKind::JavaDoc;
        case RawComment::RCK_Qt: return RawCommentKind::Qt;
        case RawComment::RCK_Merged: return RawCommentKind::Merged;
    }

    llvm_unreachable("Unknown comment kind");
}

RawComment* Parser::WalkRawComment(const clang::RawComment* RC)
{
    using namespace clang;

    auto& SM = c->getSourceManager();
    auto Comment = new AST::RawComment();
    Comment->kind = ConvertRawCommentKind(RC->getKind());
    Comment->text = RC->getRawText(SM).str();
    Comment->briefText = RC->getBriefText(c->getASTContext());

    return Comment;
}

static InlineCommandComment::RenderKind
ConvertRenderKind(std::string Kind)
{
    using namespace clang::comments;
    if (Kind == "b")
        return AST::InlineCommandComment::RenderKind::RenderBold;
    else if (Kind == "c")
        return AST::InlineCommandComment::RenderKind::RenderMonospaced;
    else if (Kind == "a")
        return AST::InlineCommandComment::RenderKind::RenderAnchor;
    else if (Kind == "e")
        return AST::InlineCommandComment::RenderKind::RenderEmphasized;
    else
        return AST::InlineCommandComment::RenderKind::RenderNormal;
    llvm_unreachable("Unknown render kind");
}

static void HandleInlineContent(const clang::comments::InlineContentComment* CK,
                                InlineContentComment* IC)
{
    IC->hasTrailingNewline = CK->hasTrailingNewline();
}

static void HandleBlockCommand(const clang::comments::BlockCommandComment* CK,
                               BlockCommandComment* BC)
{
    BC->commandId = CK->getCommandID();
    for (unsigned I = 0, E = CK->getNumArgs(); I != E; ++I)
    {
        auto Arg = BlockCommandComment::Argument();
        Arg.text = CK->getArgText(I).str();
        BC->Arguments.push_back(Arg);
    }
}

static Comment* ConvertCommentBlock(clang::comments::Comment* C, clang::CompilerInstance* CI)
{
    using namespace clang;
    using clang::comments::Comment;

    // This needs to have an underscore else we get an ICE under VS2012.
    CppSharp::CppParser::AST::Comment* _Comment = nullptr;
    auto kind = C->getCommentKind();
    if (const auto* CK = dyn_cast<const comments::FullComment>(C))
    {
        auto* FC = new FullComment();
        _Comment = FC;
        for (auto I = CK->child_begin(), E = CK->child_end(); I != E; ++I)
            FC->Blocks.push_back(static_cast<BlockContentComment*>(ConvertCommentBlock(*I, CI)));
    }
    else if (const auto* CK = dyn_cast<const comments::ParamCommandComment>(C))
    {
        auto* PC = new ParamCommandComment();
        _Comment = PC;
        HandleBlockCommand(CK, PC);
        if (CK->isParamIndexValid() && !CK->isVarArgParam())
            PC->paramIndex = CK->getParamIndex();
        PC->paragraphComment = static_cast<ParagraphComment*>(ConvertCommentBlock(CK->getParagraph(), CI));
    }
    else if (const auto* CK = dyn_cast<const comments::TParamCommandComment>(C))
    {
        auto* TC = new TParamCommandComment();
        _Comment = TC;
        HandleBlockCommand(CK, TC);
        if (CK->isPositionValid())
            for (unsigned I = 0, E = CK->getDepth(); I != E; ++I)
                TC->Position.push_back(CK->getIndex(I));
        TC->paragraphComment = static_cast<ParagraphComment*>(ConvertCommentBlock(CK->getParagraph(), CI));
    }
    else if (const auto* CK = dyn_cast<const comments::VerbatimBlockComment>(C))
    {
        auto* VB = new VerbatimBlockComment();
        _Comment = VB;
        for (auto I = CK->child_begin(), E = CK->child_end(); I != E; ++I)
            VB->Lines.push_back(static_cast<VerbatimBlockLineComment*>(ConvertCommentBlock(*I, CI)));
    }
    else if (const auto* CK = dyn_cast<const comments::VerbatimLineComment>(C))
    {
        auto* VL = new VerbatimLineComment();
        _Comment = VL;
        VL->text = CK->getText().str();
    }
    else if (const auto* CK = dyn_cast<const comments::BlockCommandComment>(C))
    {
        auto* BC = new BlockCommandComment();
        _Comment = BC;
        HandleBlockCommand(CK, BC);
        BC->paragraphComment = static_cast<ParagraphComment*>(ConvertCommentBlock(CK->getParagraph(), CI));
    }
    else if (const auto* CK = dyn_cast<const comments::ParagraphComment>(C))
    {
        auto* PC = new ParagraphComment();
        _Comment = PC;
        for (auto I = CK->child_begin(), E = CK->child_end(); I != E; ++I)
            PC->Content.push_back(static_cast<InlineContentComment*>(ConvertCommentBlock(*I, CI)));
        PC->isWhitespace = CK->isWhitespace();
    }
    else if (const auto* CK = dyn_cast<const comments::HTMLStartTagComment>(C))
    {
        auto* TC = new HTMLStartTagComment();
        _Comment = TC;
        HandleInlineContent(CK, TC);
        TC->tagName = CK->getTagName().str();
        for (unsigned I = 0, E = CK->getNumAttrs(); I != E; ++I)
        {
            auto A = CK->getAttr(I);
            auto Attr = HTMLStartTagComment::Attribute();
            Attr.name = A.Name.str();
            Attr.value = A.Value.str();
            TC->Attributes.push_back(Attr);
        }
    }
    else if (const auto* CK = dyn_cast<const comments::HTMLEndTagComment>(C))
    {
        auto* TC = new HTMLEndTagComment();
        _Comment = TC;
        HandleInlineContent(CK, TC);
        TC->tagName = CK->getTagName().str();
    }
    else if (const auto* CK = dyn_cast<const comments::TextComment>(C))
    {
        auto* TC = new TextComment();
        _Comment = TC;
        HandleInlineContent(CK, TC);
        TC->text = CK->getText().str();
    }
    else if (const auto* CK = dyn_cast<const comments::InlineCommandComment>(C))
    {
        auto* IC = new InlineCommandComment();
        _Comment = IC;
        HandleInlineContent(CK, IC);
        IC->commandId = CK->getCommandID();

        IC->commentRenderKind = ConvertRenderKind(CK->getCommandName(CI->getASTContext().getCommentCommandTraits()).str());
        for (unsigned I = 0, E = CK->getNumArgs(); I != E; ++I)
        {
            auto Arg = InlineCommandComment::Argument();
            Arg.text = CK->getArgText(I).str();
            IC->Arguments.push_back(Arg);
        }
    }
    else if (const auto* CK = dyn_cast<const comments::VerbatimBlockLineComment>(C))
    {
        auto* VL = new VerbatimBlockLineComment();
        _Comment = VL;
        VL->text = CK->getText().str();
    }
    else
        llvm_unreachable("Unknown comment kind");

    assert(_Comment && "Invalid comment instance");
    return _Comment;
}

void Parser::HandleComments(const clang::Decl* D, Declaration* Decl)
{
    using namespace clang;

    auto& Context = c->getASTContext();

    if (D->getLocation().isValid())
    {
        if (const clang::DocCommentGroup* G = Context.getDocCommentGroupForDecl(D))
            Decl->commentGroup = WalkDocCommentGroup(G, D);
    }

    const clang::RawComment* RC = Context.getRawCommentForAnyRedecl(D);
    if (!RC)
        return;

    // A comment opening or closing a Doxygen group documents the group, not the
    // declaration that happens to follow it.
    if (IsDocCommentGroupMarkup(RC))
        return;

    auto RawComment = WalkRawComment(RC);
    Decl->comment = RawComment;

    if (clang::comments::FullComment* FC = RC->parse(Context, &c->getPreprocessor(), D))
    {
        auto CB = static_cast<FullComment*>(ConvertCommentBlock(FC, c.get()));
        RawComment->fullCommentBlock = CB;
    }
}

//-----------------------------------//

static bool IsLocInRange(const clang::SourceManager& SM, clang::SourceLocation Loc,
                         clang::FileID File, unsigned Begin, unsigned End)
{
    if (Loc.isInvalid())
        return false;

    auto Decomposed = SM.getDecomposedLoc(SM.getFileLoc(Loc));
    return Decomposed.first == File && Decomposed.second >= Begin && Decomposed.second < End;
}

bool Parser::IsDocCommentGroupMarkup(const clang::RawComment* RC)
{
    auto& Context = c->getASTContext();
    auto& SM = c->getSourceManager();

    auto Begin = SM.getDecomposedLoc(SM.getFileLoc(RC->getBeginLoc()));
    auto End = SM.getDecomposedLoc(SM.getFileLoc(RC->getEndLoc()));
    if (Begin.first.isInvalid() || Begin.first != End.first)
        return false;

    for (const clang::DocCommentGroup* G : Context.getDocCommentGroupsInFile(Begin.first))
    {
        if (IsLocInRange(SM, G->getOpenLoc(), Begin.first, Begin.second, End.second + 1) ||
            IsLocInRange(SM, G->getCloseLoc(), Begin.first, Begin.second, End.second + 1))
            return true;
    }

    return false;
}

//-----------------------------------//

static void CollectParagraphLines(const clang::comments::ParagraphComment* PC,
                                  std::vector<std::string>& Lines)
{
    using namespace clang::comments;

    std::string Line;
    for (auto I = PC->child_begin(), E = PC->child_end(); I != E; ++I)
    {
        auto Inline = llvm::dyn_cast<clang::comments::InlineContentComment>(*I);
        if (auto Text = llvm::dyn_cast<clang::comments::TextComment>(*I))
            Line += Text->getText().str();

        if (Inline && Inline->hasTrailingNewline())
        {
            Lines.push_back(Line);
            Line.clear();
        }
    }

    if (!Line.empty())
        Lines.push_back(Line);
}

static std::string StripGroupMarkers(std::string Line)
{
    for (const char* Marker : { "@{", "@}", "\\{", "\\}" })
    {
        for (auto Pos = Line.find(Marker); Pos != std::string::npos; Pos = Line.find(Marker))
            Line.erase(Pos, 2);
    }

    auto First = Line.find_first_not_of(" \t");
    if (First == std::string::npos)
        return {};

    auto Last = Line.find_last_not_of(" \t");
    return Line.substr(First, Last - First + 1);
}

/// Returns the documentation text of the comment that opens a group: its
/// paragraphs, without the grouping command (a verbatim line) and the markers.
static std::string GetDocCommentGroupDescription(clang::ASTContext& Context,
                                                 clang::Preprocessor& PP,
                                                 const clang::DocCommentGroup* G,
                                                 const clang::Decl* D)
{
    using namespace clang;

    auto& SM = Context.getSourceManager();
    auto Open = SM.getDecomposedLoc(SM.getFileLoc(G->getOpenLoc()));

    auto Comments = Context.Comments.getCommentsInFile(Open.first);
    if (!Comments || Comments->empty())
        return {};

    // The comment that contains the opening marker.
    auto It = Comments->upper_bound(Open.second);
    if (It == Comments->begin())
        return {};
    --It;

    clang::RawComment* RC = It->second;
    if (Context.Comments.getCommentEndOffset(RC) <= Open.second)
        return {};

    // A marker in an ordinary comment (//@{) has no text of its own; the group is
    // described by the documentation comment directly before it, as in
    // "/// \name Accessors" followed by "//@{".
    if (RC->isOrdinaryDocGroupMarker(SM))
    {
        if (It == Comments->begin())
            return {};
        auto MarkerBegin = It->first;
        --It;

        RC = It->second;
        if (!RC->isDocumentation())
            return {};

        bool Invalid = false;
        auto Buffer = SM.getBufferData(Open.first, &Invalid);
        if (Invalid)
            return {};

        auto End = Context.Comments.getCommentEndOffset(RC);
        if (End > MarkerBegin || !Buffer.substr(End, MarkerBegin - End).trim().empty())
            return {};
    }

    auto FC = RC->parse(Context, &PP, D);
    if (!FC)
        return {};

    std::vector<std::string> Lines;
    for (auto I = FC->child_begin(), E = FC->child_end(); I != E; ++I)
    {
        if (auto PC = llvm::dyn_cast<comments::ParagraphComment>(*I))
            CollectParagraphLines(PC, Lines);
    }

    std::string Description;
    for (const auto& Line : Lines)
    {
        auto Stripped = StripGroupMarkers(Line);
        if (Stripped.empty())
            continue;

        if (!Description.empty())
            Description += '\n';
        Description += Stripped;
    }

    return Description;
}

static DocCommentGroupKind ConvertDocCommentGroupKind(clang::DocCommentGroup::GroupKind Kind)
{
    switch (Kind)
    {
        case clang::DocCommentGroup::GK_Unnamed: return DocCommentGroupKind::Unnamed;
        case clang::DocCommentGroup::GK_Member: return DocCommentGroupKind::Member;
        case clang::DocCommentGroup::GK_DefGroup: return DocCommentGroupKind::DefGroup;
        case clang::DocCommentGroup::GK_AddToGroup: return DocCommentGroupKind::AddToGroup;
        case clang::DocCommentGroup::GK_WeakGroup: return DocCommentGroupKind::WeakGroup;
    }

    llvm_unreachable("Unknown doc comment group kind");
}

AST::DocCommentGroup* Parser::WalkDocCommentGroup(const clang::DocCommentGroup* G, const clang::Decl* D)
{
    if (!G)
        return nullptr;

    auto It = walkedDocCommentGroups.find(G);
    if (It != walkedDocCommentGroups.end())
        return It->second;

    auto Group = new AST::DocCommentGroup();
    walkedDocCommentGroups[G] = Group;

    Group->kind = ConvertDocCommentGroupKind(G->getKind());
    Group->name = G->getName().str();
    Group->title = G->getTitle().str();
    Group->description = GetDocCommentGroupDescription(c->getASTContext(), c->getPreprocessor(), G, D);
    Group->parent = WalkDocCommentGroup(G->getParent(), D);

    return Group;
}
