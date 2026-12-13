#include "CodeGenListener.h"
#include "Dictionary.hpp"

#include <sstream>
#include <cctype>
#include <algorithm>
#include <type_traits>
#include <filesystem>


namespace
{
    // Registry of built-in ("native") functions whose parameter types are
    // known statically. Each entry lists the expected type per argument
    // position; if a function takes more arguments than entries listed
    // (e.g. variadic dimension arguments to ones/zeros/range), the last
    // entry is reused for every remaining position. Functions not present
    // here are treated as unknown/user-defined, so no type can be inferred.
    const std::map<std::string, std::vector<std::string>> &nativeFunctionArgTypes()
    {
        static const std::map<std::string, std::vector<std::string>> table{
            {"ones",  {"chips_int"}},
            {"zeros", {"chips_int"}},
            {"range", {"chips_int"}},
            {"imin", {"chips_int"}},
            {"fmin", {"chips_float"}},
            {"imax", {"chips_int"}},
            {"fmax", {"chips_float"}},
            {"isqrt", {"chips_int"}},
            {"fsqrt", {"chips_float"}},
            {"sin",   {"chips_float"}},
            {"cos",   {"chips_float"}},
            {"tan",   {"chips_float"}},
            {"asin",  {"chips_float"}},
            {"acos",  {"chips_float"}},
            {"atan",  {"chips_float"}},
            {"exp",   {"chips_float"}},
            {"log",   {"chips_float"}}
        };
        return table;
    }

    std::string nativeFunctionArgType(const std::string &fname, std::size_t argIndex)
    {
        const auto &table = nativeFunctionArgTypes();
        const auto it = table.find(fname);
        if (it == table.end() || it->second.empty())
            return "chips_any";

        const auto &types = it->second;
        return types[std::min(argIndex, types.size() - 1)];
    }

    std::string runtimeFunctionName(const std::string &fname, const std::string &firstArgType)
    {
        if (fname == "random")
            return "randin01";
        if (fname == "isFresh")
            return "is_fresh";
        if (fname == "min")
            return firstArgType == "chips_float" ? "fmin" : "imin";
        if (fname == "max")
            return firstArgType == "chips_float" ? "fmax" : "imax";
        if (fname == "sqrt")
            return firstArgType == "chips_float" ? "fsqrt" : "isqrt";
        return fname;
    }

    std::string runtimeFunctionReturnType(const std::string &runtimeName)
    {
        if (runtimeName == "randin01")
            return "chips_float";
        if (runtimeName == "is_fresh")
            return "chips_bool";
        if (runtimeName == "imin" || runtimeName == "imax" || runtimeName == "isqrt" ||
            runtimeName == "ones" || runtimeName == "zeros" || runtimeName == "range")
            return "chips_int";
        if (runtimeName == "fmin" || runtimeName == "fmax" || runtimeName == "fsqrt" ||
            runtimeName == "sin" || runtimeName == "cos" || runtimeName == "tan" || 
            runtimeName == "asin" || runtimeName == "acos" || runtimeName == "atan" ||
            runtimeName == "exp" || runtimeName == "log")
            return "chips_float";
        return "chips_int /* unresolved function return type */";
    }
}

std::string CodeGenListener::contextualParamName(const std::string &name)
{
    return "ctx_" + name;
}

ChipsGenerationError::ChipsGenerationError(std::size_t line, std::size_t column, const std::string &message)
    : std::runtime_error("line " + std::to_string(line) + ":" + std::to_string(column) + ": " + message),
      line_(line), column_(column), message_(message)
{
}

void CodeGenListener::fail(antlr4::ParserRuleContext *where, const std::string &message)
{
    std::size_t line = 0;
    std::size_t column = 0;
    if (where && where->getStart())
    {
        line = where->getStart()->getLine();
        column = where->getStart()->getCharPositionInLine() + 1;
    }
    throw ChipsGenerationError(line, column, message);
}

std::string CodeGenListener::capitalize(const std::string &s)
{
    std::string r = s;
    if (!r.empty())
        r[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(r[0])));
    return r;
}

bool CodeGenListener::lookupVarType(const std::string &name, std::string &type) const
{
    if (!std::holds_alternative<ChipsParser::Collective_op_defContext*>(current_def))
    {
        const auto it = vars_for_def_.find(current_def);
        if (it != vars_for_def_.end())
        {
            const auto local = it->second.find(name);
            if (local != it->second.end())
            {
                type = local->second;
                return true;
            }
        }
    }

    if (const auto *l = std::get_if<ChipsParser::L_function_defContext*>(&current_def))
    {
        if (dico.lookupL(*l, name, type))
            return true;
        for (auto *p : (*l)->df_parameter_decl())
            if (p->IDENTIFIER()->getText() == name)
            {
                type = dfTypeName(p->df_type());
                return true;
            }
        return lookupContextualType(name, type);
    }

    if (const auto *ph = std::get_if<ChipsParser::P_function_defContext*>(&current_def))
    {
        if (dico.lookupP(*ph, name, type))
            return true;
        for (auto *p : (*ph)->pdf_parameter_decl())
            if (p->IDENTIFIER()->getText() == name)
            {
                type = dfTypeName(pdfParameterType(p));
                return true;
            }
        return lookupContextualType(name, type);
    }

    if (std::holds_alternative<ChipsParser::Collective_op_defContext*>(current_def))
    {
        auto *cctx = std::get<ChipsParser::Collective_op_defContext*>(current_def);
        if (isSpreadOp(cctx) ? dico.lookupSpread(cctx, name, type) : dico.lookupCollect(cctx, name, type))
            return true;
        const auto it = vars_for_def_.find(current_def);
        if (it != vars_for_def_.end())
        {
            const auto local = it->second.find(name);
            if (local != it->second.end())
            {
                type = local->second;
                return true;
            }
        }
        for (auto *field : cctx->c_signature()->cdf_defaulted_decl())
            if (field->IDENTIFIER()->getText() == name)
            {
                type = dfTypeName(field->df_type());
                return true;
            }
        return false;
    }

    return false;
}

bool CodeGenListener::isParameterOfCurrentDef(const std::string &name) const
{
    if (const auto *l = std::get_if<ChipsParser::L_function_defContext*>(&current_def))
    {
        for (auto *p : (*l)->df_parameter_decl())
            if (p->IDENTIFIER()->getText() == name)
                return true;
    }
    if (const auto *ph = std::get_if<ChipsParser::P_function_defContext*>(&current_def))
    {
        for (auto *p : (*ph)->pdf_parameter_decl())
            if (p->IDENTIFIER()->getText() == name)
                return true;
    }
    return false;
}

bool CodeGenListener::isContextualOfCurrentDef(const std::string &name) const
{
    std::string type;
    return lookupContextualType(name, type);
}

bool CodeGenListener::lookupContextualType(const std::string &name, std::string &type) const
{
    const auto it = fn_contextuals_.find(current_def);
    if (it == fn_contextuals_.end())
        return false;
    const auto found = it->second.find(name);
    if (found == it->second.end())
        return false;
    type = found->second;
    return true;
}

void CodeGenListener::collectFunctionContextualUses(antlr4::tree::ParseTree *node, std::vector<std::pair<std::string, antlr4::ParserRuleContext *>> &uses)
{
    if (auto *read = dynamic_cast<ChipsParser::VarContextContext *>(node))
        uses.emplace_back(read->IDENTIFIER()->getText(), read);
    else if (auto *write = dynamic_cast<ChipsParser::StatementContextualAssignmentContext *>(node))
        uses.emplace_back(write->IDENTIFIER()->getText(), write);
    for (auto *child : node->children)
        collectFunctionContextualUses(child, uses);
}

void CodeGenListener::computeFunctionContextuals(antlr4::tree::ParseTree *defCtx, const ObjectType *ownKey)
{
    std::vector<std::pair<std::string, antlr4::ParserRuleContext *>> uses;
    collectFunctionContextualUses(defCtx, uses);

    std::map<std::string, std::string> resolved;
    for (const auto &[name, where] : uses)
        for (antlr4::tree::ParseTree *up = where->parent; up && up != defCtx; up = up->parent)
            if (dynamic_cast<ChipsParser::Init_sectionContext *>(up))
                fail(where, "'ctx." + name + "' cannot be used in the init section of a function");

    for (const auto &[name, where] : uses)
    {
        if (resolved.count(name))
            continue;

        if (ownKey)
        {
            const auto own = ctx_vars_.find(*ownKey);
            if (own != ctx_vars_.end())
            {
                const auto declared = std::find_if(own->second.begin(), own->second.end(),
                    [&](const std::pair<std::string, std::string> &v) { return v.second == name; });
                if (declared != own->second.end())
                {
                    resolved[name] = declared->first;
                    continue;
                }
            }
        }

        std::set<std::string> types;
        for (const auto &[key, vars] : ctx_vars_)
            for (const auto &[type, varName] : vars)
                if (varName == name)
                    types.insert(type);

        if (types.empty())
            fail(where, "'ctx." + name + "' is not declared as a contextual variable by any object or physical function");
        if (types.size() > 1)
            fail(where, "'ctx." + name + "' is declared with different types by several objects or physical functions, its type is ambiguous");
        resolved[name] = *types.begin();
    }
    fn_contextuals_[current_def] = resolved;
}
bool CodeGenListener::isInnerOfCurrentDef(const std::string &name) const
{
    std::string type;
    if (const auto *l = std::get_if<ChipsParser::L_function_defContext*>(&current_def))
        return dico.lookupL(*l, name, type);
    if (const auto *ph = std::get_if<ChipsParser::P_function_defContext*>(&current_def))
        return dico.lookupP(*ph, name, type);
    return false;
}

bool CodeGenListener::isLocalOfCurrentDef(const std::string &name) const
{
    const auto it = vars_for_def_.find(current_def);
    return it != vars_for_def_.end() && it->second.count(name) != 0;
}

std::string CodeGenListener::currentDefName() const
{
    return std::visit(
        [](auto *c) -> std::string
        {
            if constexpr (std::is_same_v<decltype(c), ChipsParser::Collective_op_defContext *>)
                return c->c_signature()->IDENTIFIER(0)->getText();
            else
                return c->IDENTIFIER()->getText();
        },
        current_def);
}
CodeGenListener::ResolvedVariable CodeGenListener::resolveVariable(const std::string &name, antlr4::ParserRuleContext *where) const
{
    if (isLocalOfCurrentDef(name))
        return {name, name};

    struct VariableKind
    {
        std::string suffix;
        std::string kind;
        bool (CodeGenListener::*check)(const std::string &) const;
    };
    static const std::vector<VariableKind> kinds{
        {"_in", "parameter", &CodeGenListener::isParameterOfCurrentDef},
        {"_ctx", "contextual variable", &CodeGenListener::isContextualOfCurrentDef},
        {"_inner", "internal variable", &CodeGenListener::isInnerOfCurrentDef}};

    std::vector<const VariableKind *> matches;
    for (const auto &k : kinds)
        if ((this->*k.check)(name))
            matches.push_back(&k);

    if (matches.size() == 1)
        return {name, name + matches.front()->suffix};

    if (matches.size() > 1)
    {
        std::string kindList;
        std::string suffixedList;
        for (std::size_t i = 0; i < matches.size(); ++i)
        {
            const std::string sep = i == 0 ? "" : (i + 1 == matches.size() ? " and " : ", ");
            kindList += sep + "a " + matches[i]->kind;
            suffixedList += sep + "'" + name + matches[i]->suffix + "'";
        }
        fail(where,
            "'" + name + "' in '" + currentDefName() + "' is ambiguous: it is " + kindList +
            "; write " + suffixedList + " to say which one is meant");
    }

    for (const auto &k : kinds)
    {
        if (name.size() <= k.suffix.size() ||
            name.compare(name.size() - k.suffix.size(), k.suffix.size(), k.suffix) != 0)
            continue;

        const std::string base = name.substr(0, name.size() - k.suffix.size());
        if ((this->*k.check)(base))
            return {base, name};

        fail(where,
            "'" + name + "' in '" + currentDefName() + "' refers to a " + k.kind + " named '" + base +
            "', but no " + k.kind + " with that name exists");
    }
    return {name, name};
}

std::string CodeGenListener::resolveVariableReference(const std::string &name, antlr4::ParserRuleContext *where) const
{
    return resolveVariable(name, where).emitted;
}
std::string CodeGenListener::translateStatements(
    const std::vector<ChipsParser::StatementContext *> &statements, int indent, bool inScope)
{
    std::ostringstream oss;
    for (auto *stmt : statements)
    {
        oss << translateStatement(stmt, indent, inScope);
    }
    return oss.str();
}

std::string CodeGenListener::sourceText(antlr4::ParserRuleContext *ctx)
{
    std::string raw;
    auto *start = ctx->getStart();
    auto *stop = ctx->getStop();
    if (start && stop && start->getInputStream() && stop->getStopIndex() >= start->getStartIndex())
        raw = start->getInputStream()->getText(antlr4::misc::Interval(start->getStartIndex(), stop->getStopIndex()));
    else
        raw = ctx->getText();

    std::string out;
    bool lastWasSpace = false;
    for (char c : raw)
    {
        const bool space = std::isspace(static_cast<unsigned char>(c)) != 0;
        if (space)
        {
            if (!lastWasSpace && !out.empty())
                out += ' ';
            lastWasSpace = true;
            continue;
        }
        lastWasSpace = false;
        if (c == '\\' || c == '"')
            out += '\\';
        out += c;
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out;
}

void CodeGenListener::setMaxTicks(long long maxTicks)
{
    maxTicks_ = maxTicks;
}

void CodeGenListener::setProbeDir(const std::string &path)
{
    probeDir_ = path;
}

std::string CodeGenListener::escapeCString(const std::string &text)
{
    std::string out;
    for (char c : text)
    {
        if (c == '\\' || c == '"')
            out += '\\';
        out += c;
    }
    return out;
}

void CodeGenListener::setSourcePath(const std::string &path)
{
    sourcePath_ = escapeCString(path);
}

void CodeGenListener::setSourceSegments(const std::vector<std::pair<int, std::string>> &segments)
{
    sourceSegments_.clear();
    for (const auto &[firstLine, path] : segments)
        sourceSegments_.emplace_back(firstLine, escapeCString(path));
}

std::string CodeGenListener::statementGuard(antlr4::ParserRuleContext *ctx, int indent, const std::string &) const
{
    const std::size_t line = ctx->getStart() ? ctx->getStart()->getLine() : 0;
    const std::size_t column = ctx->getStart() ? ctx->getStart()->getCharPositionInLine() + 1 : 0;
    return std::string(indent, ' ') + "chips_diag::at(" + std::to_string(line) + ", " + std::to_string(column) + ");\n";
}

std::string CodeGenListener::translateStatement(ChipsParser::StatementContext *stmt, int indent, bool inScope)
{
    std::string text;
    if (auto *loop = dynamic_cast<ChipsParser::StatementLoopContext *>(stmt))
        text = "for " + loop->loop_statement()->IDENTIFIER()->getText() + " in " + sourceText(loop->loop_statement()->loop_in());
    else if (auto *ifElse = dynamic_cast<ChipsParser::StatementIfElseContext *>(stmt))
        text = "if (" + sourceText(ifElse->if_else_statement()->if_statement()->expr()) + ")";
    else if (auto *ifOnly = dynamic_cast<ChipsParser::StatementIfContext *>(stmt))
        text = "if (" + sourceText(ifOnly->if_statement()->expr()) + ")";
    else
        text = sourceText(stmt);
    return statementGuard(stmt, indent, text) + translateStatementBody(stmt, indent, inScope);
}

std::string CodeGenListener::translateCStatement(ChipsParser::C_statementContext *stmt, int indent)
{
    std::string text;
    if (auto *loop = dynamic_cast<ChipsParser::CollectiveLoopStatementContext *>(stmt))
        text = "for " + loop->c_loop_statement()->IDENTIFIER()->getText() + " in " + sourceText(loop->c_loop_statement()->c_loop_in());
    else if (auto *ifElse = dynamic_cast<ChipsParser::CollectiveIfElseStatementContext *>(stmt))
        text = "if (" + sourceText(ifElse->c_if_else_statement()->c_if_statement()->c_expr()) + ")";
    else if (auto *ifOnly = dynamic_cast<ChipsParser::CollectiveIfStatementContext *>(stmt))
        text = "if (" + sourceText(ifOnly->c_if_statement()->c_expr()) + ")";
    else
        text = sourceText(stmt);
    return statementGuard(stmt, indent, text) + translateCStatementBody(stmt, indent);
}

std::string CodeGenListener::translateStatementBody(ChipsParser::StatementContext *stmt, int indent, bool inScope)
{

    if (auto *loop = dynamic_cast<ChipsParser::StatementLoopContext *>(stmt))
    {
        return translateLoop(loop->loop_statement(), indent);
    }

    if (auto *ifElse = dynamic_cast<ChipsParser::StatementIfElseContext *>(stmt))
    {
        return translateIfElse(ifElse->if_else_statement(), indent);
    }

    if (auto *ifOnly = dynamic_cast<ChipsParser::StatementIfContext *>(stmt))
    {
        return translateIf(ifOnly->if_statement(), indent);
    }

    if (auto *decl = dynamic_cast<ChipsParser::StatementDeclarationContext *>(stmt))
    {
        return translateDecl(decl, indent, inScope);
    }

    if (auto *assign = dynamic_cast<ChipsParser::StatementAssignmentContext *>(stmt))
    {
        return translateAssignment(assign, indent);
    }

    if (auto *assign = dynamic_cast<ChipsParser::StatementContextualAssignmentContext *>(stmt))
    {
        return translateContextualAssignment(assign, indent);
    }

    if (auto *probe = dynamic_cast<ChipsParser::StatementProbeContext *>(stmt))
    {
        return translateProbe(probe, indent);
    }

    if (auto *fromfile = dynamic_cast<ChipsParser::StatementFromFileContext *>(stmt))
    {
        return translateFromFile(fromfile, indent);
    }

    // std::string pad(indent, ' ');
    // std::string text("");
    // antlr4::misc::Interval interval = stmt->getSourceInterval();
    // for (int i = interval.a; i <= interval.b; i++)
    // {
    //     text += tokens_.get(i)->getText();
    // }
    // std::cout << "unhandled: " << text << std::endl;
    // std::cout << "(it has been copied verbatim)" << std::endl;
    // return pad + text + "\n";
    fail(stmt, "unsupported statement in definition '" + currentDefName() + "': " + sourceText(stmt));
}

std::string CodeGenListener::translateProbe(ChipsParser::StatementProbeContext *ctx, int indent)
{
    for (antlr4::tree::ParseTree *up = ctx->parent; up; up = up->parent)
        if (dynamic_cast<ChipsParser::With_sectionContext *>(up))
            fail(ctx, "probe can only be used in the init and then sections of a function");

    const std::string location = probeLocation(ctx);
    const std::size_t column = location.rfind(':');
    const std::size_t line = location.rfind(':', column - 1);
    const std::string stem = currentDefName() + "_l" + location.substr(line + 1, column - line - 1) + "c" +
                             location.substr(column + 1);
    return std::string(indent, ' ') + "chips_probe(chips_instance, chips_ticks, \"" + escapeCString(stem) + "\", \"" +
           location + "\", \"" + escapeCString(sourceText(ctx->expr())) + "\", " +
           translateExpr(ctx->expr()) + ");\n";
}

std::string CodeGenListener::probeLocation(antlr4::ParserRuleContext *ctx) const
{
    const int line = ctx->getStart() ? static_cast<int>(ctx->getStart()->getLine()) : 0;
    const int column = ctx->getStart() ? static_cast<int>(ctx->getStart()->getCharPositionInLine()) + 1 : 0;
    std::string path = sourcePath_;
    int localLine = line;
    for (const auto &[firstLine, segmentPath] : sourceSegments_)
        if (firstLine <= line)
        {
            path = segmentPath;
            localLine = line - firstLine + 1;
        }
    const std::size_t slash = path.find_last_of('/');
    if (slash != std::string::npos)
        path = path.substr(slash + 1);
    return path + ":" + std::to_string(localLine) + ":" + std::to_string(column);
}

void CodeGenListener::rejectProbes(antlr4::tree::ParseTree *node)
{
    if (!node)
        return;
    if (auto *probe = dynamic_cast<ChipsParser::StatementProbeContext *>(node))
        fail(probe, "probe can only be used in the init and then sections of a function");
    for (auto *child : node->children)
        rejectProbes(child);
}

bool CodeGenListener::containsSimulationOnlyStatements(antlr4::tree::ParseTree *node)
{
    if (dynamic_cast<ChipsParser::StatementProbeContext *>(node) ||
        dynamic_cast<ChipsParser::StatementFromFileContext *>(node))
        return true;
    for (auto *child : node->children)
        if (containsSimulationOnlyStatements(child))
            return true;
    return false;
}

std::string CodeGenListener::probeParams(antlr4::tree::ParseTree *defCtx)
{
    return containsSimulationOnlyStatements(defCtx) ? "[[maybe_unused]] const std::string &chips_instance, [[maybe_unused]] int chips_ticks" : "";
}

void CodeGenListener::collectFromFiles(antlr4::tree::ParseTree *node, std::vector<ChipsParser::StatementFromFileContext *> &out)
{
    if (auto *ff = dynamic_cast<ChipsParser::StatementFromFileContext *>(node))
        out.push_back(ff);
    for (auto *child : node->children)
        collectFromFiles(child, out);
}

std::string CodeGenListener::translateFromFileReads(antlr4::tree::ParseTree *section, const std::string &function, int indent)
{
    fromFileLines_.clear();
    std::vector<ChipsParser::StatementFromFileContext *> reads;
    collectFromFiles(section, reads);

    std::string out;
    for (auto *ff : reads)
    {
        const std::string mode = ff->STRING(1)->getText();
        if (mode != "\"ONCE\"" && mode != "\"LOOP\"" && mode != "\"TIMED\"")
            fail(ff, "unknown fromfile mode " + mode + ", expected \"ONCE\", \"LOOP\" or \"TIMED\"");

        const std::pair<std::string, std::string> key{fromFilePath(ff, ff->STRING(0)->getText()), mode};
        if (fromFileLines_.count(key))
            continue;

        const std::string var = "chips_fromfile_line_" + std::to_string(fromFileLines_.size());
        fromFileLines_[key] = var;
        out += statementGuard(ff, indent, "") + std::string(indent, ' ') + "const std::vector<std::string> " + var +
               " = chips_fromfile_next_line(chips_fromfile_stream(chips_instance, \"" + function + "\\x1f\" " +
                              key.first + "), \"" + probeLocation(ff) + "\", " + key.first + ", " + mode + ", chips_ticks);\n";
    }
    return out;
}

std::string CodeGenListener::fromFilePath(antlr4::ParserRuleContext *ctx, const std::string &literal) const
{
    std::filesystem::path file(literal.substr(1, literal.size() - 2));
    if (file.is_relative())
    {
        const int line = ctx->getStart() ? static_cast<int>(ctx->getStart()->getLine()) : 0;
        std::string escaped = sourcePath_;
        for (const auto &[firstLine, segmentPath] : sourceSegments_)
            if (firstLine <= line)
                escaped = segmentPath;
        std::string source;
        for (std::size_t i = 0; i < escaped.size(); ++i)
        {
            if (escaped[i] == '\\' && i + 1 < escaped.size())
                ++i;
            source += escaped[i];
        }
        file = std::filesystem::path(source).parent_path() / file;
    }
    return "\"" + escapeCString(std::filesystem::weakly_canonical(std::filesystem::absolute(file)).string()) + "\"";
}

std::string CodeGenListener::translateFromFile(ChipsParser::StatementFromFileContext *ctx, int indent)
{
    const std::string path = fromFilePath(ctx, ctx->STRING(0)->getText());
    const auto line = fromFileLines_.find({path, ctx->STRING(1)->getText()});
    if (line == fromFileLines_.end())
        fail(ctx, "fromfile can only be used in the init and then sections of a function");

    const ResolvedVariable target = resolveVariable(ctx->IDENTIFIER()->getText(), ctx);
    std::string chipType;
    if (!lookupVarType(target.base, chipType))
        fail(ctx, "'" + target.base + "' is not a variable known by '" + currentDefName() + "'");

    std::string native;
    if (chipType == "chips_int")
        native = "int";
    else if (chipType == "chips_float")
        native = "double";
    else if (chipType == "chips_bool")
        native = "bool";
    else
        fail(ctx, "fromfile cannot assign a value of type '" + chipType + "'");

    std::string indices;
    for (auto *e : ctx->suffixes(1)->expr())
        indices += (indices.empty() ? "" : ", ") + std::string("static_cast<int>(") + translateExpr(e) + ")";

        return std::string(indent, ' ') + target.emitted + translateLhsSuffixes(ctx->suffixes(0)) + " = " +
           "chips_fromfile_value<" + native + ">(" + line->second + ", \"" + probeLocation(ctx) + "\", " + path + ")" +
           translateSuffixes(ctx->suffixes(1)) + ";\n";
}

std::string generateUniqueiterableName(const std::map<std::string, std::string>& used_names) {
    std::size_t idx = 0;
    while (true) {
        std::string candidate = "i" + std::to_string(idx);
        if (used_names.find(candidate) == used_names.end()) return candidate;
        ++idx;
    }
}

std::string CodeGenListener::translateLoop(ChipsParser::Loop_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::string varName = ctx->IDENTIFIER()->getText();
    auto *loopIn = ctx->loop_in();
    std::string source = loopIn->IDENTIFIER()->getText();
    if (loopIn->expr().empty())
        source = resolveVariableReference(source, loopIn);

    std::ostringstream oss;

    if (loopIn->expr().empty())
    {
        for (auto *idx : loopIn->suffixes()->expr())
        {
            source += "[" + translateExpr(idx) + "]";
        }

        oss << pad << "for (auto " << varName << " : " << source << ")\n";
        oss << pad << "{\n";
        oss << translateStatements(ctx->statement(), indent + 4, true);
        oss << pad << "}\n";
    }
    else
    {
        // foreach x in y(a, b) { ... }
        // y(a, b) is called once to build a generator; the generator is then
        // invoked once per iteration to produce the next value of x.
        std::string argList;
        auto args = loopIn->expr();
        for (size_t i = 0; i < args.size(); ++i)
        {
            if (i)
                argList += ", ";
            argList += translateExpr(args[i]);
        }

        std::string genVar = varName;
        std::string indices("");
        for (auto *idx : loopIn->suffixes()->expr())
        {
            indices += "[" + translateExpr(idx) + "]";
        }

        std::string iterableName = generateUniqueiterableName(vars_for_def_[current_def]);
        storeVar(current_def,genVar,"chips_int");

        oss << pad << "{\n";
        oss << pad << "    auto " << iterableName << " = " << source << "(" << argList << ")" + indices + ";\n";
        oss << pad << "    for(chips_int "+genVar+"{0}; "+genVar+" < " + iterableName + ".size(); "+genVar+" = "+genVar+"+chips_int{1}) {\n";
        oss << translateStatements(ctx->statement(), indent + 8, true);
        oss << pad << "    }\n";
        oss << pad << "}\n";
    }

    return oss.str();
}

std::string CodeGenListener::translateIf(ChipsParser::If_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::string cond = translateExpr(ctx->expr());

    std::ostringstream oss;
    oss << pad << "if (" << cond << ")\n";
    oss << pad << "{\n";
    oss << translateStatements(ctx->statement(), indent + 4, true);
    oss << pad << "}\n";
    return oss.str();
}

std::string CodeGenListener::translateIfElse(ChipsParser::If_else_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');

    std::ostringstream oss;
    oss << translateIf(ctx->if_statement(), indent);
    oss << pad << "else\n";
    oss << pad << "{\n";
    oss << translateStatements(ctx->statement(), indent + 4, true);
    oss << pad << "}\n";
    return oss.str();
}

std::string CodeGenListener::translateSuffixes(ChipsParser::SuffixesContext *s)
{
    std::vector<std::string> dimExprs;
    for (auto *e : s->expr())
    {
        dimExprs.emplace_back(translateExpr(e));
    }

    std::ostringstream oss;
    if(dimExprs.size()!=0){
        for (size_t i = 0; i < dimExprs.size(); ++i)
        {
            oss << '[' << dimExprs[i] << ']';
        }
        oss << ".to_chips()";
    }
    return oss.str();
}

std::string CodeGenListener::translateLhsSuffixes(ChipsParser::SuffixesContext *s)
{
    std::string out;
    if (!s)
        return out;
    for (auto *e : s->expr())
        out += "[" + translateExpr(e) + "]";
    return out;
}

std::string CodeGenListener::translateCLhsSuffixes(ChipsParser::C_suffixesContext *s)
{
    std::string out;
    if (!s)
        return out;
    for (auto *e : s->c_stopless_expr())
        out += "[" + translateCStoplessExpr(e) + "]";
    return out;
}

std::string CodeGenListener::shapedValue(const std::string &chipsType, const std::vector<std::string> &dims)
{
    std::string native = "int";
    std::string defaultValue = "0";
    if (chipsType == "chips_float")
    {
        native = "double";
        defaultValue = "0.0";
    }
    else if (chipsType == "chips_bool")
    {
        native = "bool";
        defaultValue = "false";
    }

    std::string dimList;
    for (const auto &d : dims)
        dimList += (dimList.empty() ? "" : ", ") + d;
    return "chips_make_shaped<" + native + ">(" + defaultValue + ", {" + dimList + "})";
}

std::string CodeGenListener::translateDecl(ChipsParser::StatementDeclarationContext *ctx, int indent, bool inScope)
{
    std::string chipsType = chipsTypeFor(ctx->df_type());
    std::string varName = ctx->IDENTIFIER()->getText();
    std::string pad(indent, ' ');

    std::vector<std::string> dims;
    if (auto *suffixes = ctx->suffixes())
        for (auto *e : suffixes->expr())
            dims.push_back(translateExpr(e));

    if (!inScope)
    {
        if (std::holds_alternative<ChipsParser::L_function_defContext *>(current_def))
            dico.addLogical(std::get<ChipsParser::L_function_defContext *>(current_def), varName, chipsType);
        else if (std::holds_alternative<ChipsParser::P_function_defContext *>(current_def))
            dico.addPhysical(std::get<ChipsParser::P_function_defContext *>(current_def), varName, chipsType);

        std::string out;
        if (!dims.empty())
            out += pad + "chips_reset(" + varName + "_inner, " + shapedValue(chipsType, dims) + ");\n";
        if (ctx->ASSIGN())
            out += pad + varName + "_inner = " + translateExpr(ctx->expr()) + ";\n";
        return out;
    }

    if (!std::holds_alternative<ChipsParser::Collective_op_defContext *>(current_def))
        storeVar(current_def, varName, chipsType);

    std::string out = pad + chipsType + " " + varName + " = " + shapedValue(chipsType, dims) + ";\n";
    if (ctx->ASSIGN())
        out += pad + varName + " = " + translateExpr(ctx->expr()) + ";\n";
    return out;
}
std::string CodeGenListener::translateAssignment(ChipsParser::StatementAssignmentContext *ctx, int indent)
{
    std::string varName = resolveVariableReference(ctx->IDENTIFIER()->getText(), ctx);
    std::string pad(indent, ' ');
    return pad + varName + translateLhsSuffixes(ctx->suffixes()) + " = " + translateExpr(ctx->expr()) + ";\n";
}

std::string CodeGenListener::translateContextualAssignment(ChipsParser::StatementContextualAssignmentContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    const std::string varName = ctx->IDENTIFIER()->getText();

    if (!isContextualOfCurrentDef(varName))
        fail(ctx, "'ctx." + varName + "' is not a contextual variable known by this function");

    std::ostringstream oss;
    oss << pad << varName << "_ctx" << translateLhsSuffixes(ctx->suffixes()) << " = " << translateExpr(ctx->expr()) << ";\n";
    return oss.str();
}
std::string CodeGenListener::translateFunction(ChipsParser::FunctionContext *ctx)
{
    const auto &args = ctx->expr();
    const std::string firstArgType = args.empty() ? std::string{} : chipsTypeFor(args.front());

    std::ostringstream out;
    out << runtimeFunctionName(ctx->IDENTIFIER()->getText(), firstArgType) << '(';

    for (size_t i = 0; i < args.size(); ++i)
    {
        out << translateExpr(args[i]);
        if (i + 1 < args.size())
            out << ", ";
    }
    out << ')';
    return out.str();
}

std::string CodeGenListener::translateExpr(ChipsParser::ExprContext *ctx)
{
    if (auto *geq = dynamic_cast<ChipsParser::GEQContext *>(ctx))
        return translateExpr0(geq->expr0()) + " >= " + translateExpr(geq->expr());

    if (auto *gt = dynamic_cast<ChipsParser::GTContext *>(ctx))
        return translateExpr0(gt->expr0()) + " > " + translateExpr(gt->expr());

    if (auto *orctx = dynamic_cast<ChipsParser::ORContext *>(ctx))
        return translateExpr0(orctx->expr0()) + " || " + translateExpr(orctx->expr());

    if (auto *andctx = dynamic_cast<ChipsParser::ANDContext *>(ctx))
        return translateExpr0(andctx->expr0()) + " && " + translateExpr(andctx->expr());

    if (auto *lt = dynamic_cast<ChipsParser::LTContext *>(ctx))
        return translateExpr0(lt->expr0()) + " < " + translateExpr(lt->expr());

    if (auto *leq = dynamic_cast<ChipsParser::LEQContext *>(ctx))
        return translateExpr0(leq->expr0()) + " <= " + translateExpr(leq->expr());

    if (auto *neq = dynamic_cast<ChipsParser::NEQContext *>(ctx))
        return translateExpr0(neq->expr0()) + " != " + translateExpr(neq->expr());

    if (auto *eq = dynamic_cast<ChipsParser::EQContext *>(ctx))
        return translateExpr0(eq->expr0()) + " == " + translateExpr(eq->expr());

    if (auto *pass0 = dynamic_cast<ChipsParser::PassExpr0Context *>(ctx))
        return translateExpr0(pass0->expr0());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateExpr0(ChipsParser::Expr0Context *ctx)
{
    if (auto *sub = dynamic_cast<ChipsParser::SUBContext *>(ctx))
        return translateExpr01(sub->expr01()) + " - " + translateExpr0(sub->expr0());

    if (auto *plus = dynamic_cast<ChipsParser::PLUSContext *>(ctx))
        return translateExpr01(plus->expr01()) + " + " + translateExpr0(plus->expr0());

    if (auto *pass01 = dynamic_cast<ChipsParser::PassExpr01Context *>(ctx))
        return translateExpr01(pass01->expr01());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateExpr01(ChipsParser::Expr01Context *ctx)
{
    if (auto *neg = dynamic_cast<ChipsParser::NegateContext *>(ctx))
        return "-" + translateExpr1(neg->expr1());

    if (auto *pass1 = dynamic_cast<ChipsParser::PassExpr1Context *>(ctx))
        return translateExpr1(pass1->expr1());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateExpr1(ChipsParser::Expr1Context *ctx)
{
    if (auto *div = dynamic_cast<ChipsParser::DIVContext *>(ctx))
        return translateExpr2(div->expr2()) + " / " + translateExpr1(div->expr1());

    if (auto *notexpr = dynamic_cast<ChipsParser::NOTContext *>(ctx))
        return "!" + translateExpr2(notexpr->expr2());

    if (auto *mod = dynamic_cast<ChipsParser::MODContext *>(ctx))
        return translateExpr2(mod->expr2()) + " % " + translateExpr1(mod->expr1());

    if (auto *mult = dynamic_cast<ChipsParser::MULTContext *>(ctx))
        return translateExpr2(mult->expr2()) + " * " + translateExpr1(mult->expr1());

    if (auto *pass2 = dynamic_cast<ChipsParser::PassExpr2Context *>(ctx))
        return translateExpr2(pass2->expr2());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateExpr2(ChipsParser::Expr2Context *ctx)
{
    if (auto *casting = dynamic_cast<ChipsParser::CastAsContext *>(ctx))
        return "static_cast<chips_" + casting->cast()->df_type()->getText() + ">(" + translateExpr(casting->cast()->expr()) + ")";

    if (auto *fctcall = dynamic_cast<ChipsParser::FunctionContext *>(ctx))
        return translateFunction(fctcall);

    if (auto *literal = dynamic_cast<ChipsParser::BoolLiteralContext *>(ctx))
        return "chips_bool{" + literal->BOOL()->getText() + "}";

    if (auto *literal = dynamic_cast<ChipsParser::FloatLiteralContext *>(ctx))
        return "chips_float{" + literal->FLOAT()->getText() + "}";

    if (auto *literal = dynamic_cast<ChipsParser::IntLiteralContext *>(ctx))
        return "chips_int{" + literal->INT()->getText() + "}";

    if (auto *variable = dynamic_cast<ChipsParser::VarContext *>(ctx))
        return resolveVariableReference(variable->IDENTIFIER()->getText(), variable) + translateSuffixes(variable->suffixes());

    if (auto *parens = dynamic_cast<ChipsParser::ParensContext *>(ctx))
        return "(" + translateExpr(parens->expr()) + ")";
    
    if (auto *ctxvar = dynamic_cast<ChipsParser::VarContextContext *>(ctx))
    {
        const std::string varName = ctxvar->IDENTIFIER()->getText();
        if (!isContextualOfCurrentDef(varName))
            fail(ctxvar, "'ctx." + varName + "' is not a contextual variable known by '" + currentDefName() + "'");
        return varName + "_ctx" + translateSuffixes(ctxvar->suffixes());
    }

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::Df_typeContext *typeCtx)
{
    return dfTypeName(typeCtx);
}

std::string CodeGenListener::dfTypeName(ChipsParser::Df_typeContext *typeCtx)
{
    if (dynamic_cast<ChipsParser::BoolTypeContext *>(typeCtx))
        return "chips_bool";
    if (dynamic_cast<ChipsParser::IntTypeContext *>(typeCtx))
        return "chips_int";
    if (dynamic_cast<ChipsParser::FloatTypeContext *>(typeCtx))
        return "chips_float";
    return "/* unknown type */";
}

ChipsParser::Df_typeContext *CodeGenListener::pdfParameterType(ChipsParser::Pdf_parameter_declContext *param)
{
    auto *ptype = param->pdf_parameter_type();
    if (auto *f = dynamic_cast<ChipsParser::FunctionParameterTypeContext *>(ptype))
        return f->df_type();
    if (auto *sensor = dynamic_cast<ChipsParser::SensorParameterTypeContext *>(ptype))
        return sensor->df_type();
    return nullptr;
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::ExprContext *ctx)
{
    if (auto *geq = dynamic_cast<ChipsParser::GEQContext *>(ctx))
        return "chips_bool";
    if (auto *gt = dynamic_cast<ChipsParser::GTContext *>(ctx))
        return "chips_bool";
    if (auto *orctx = dynamic_cast<ChipsParser::ORContext *>(ctx))
        return "chips_bool";
    if (auto *andctx = dynamic_cast<ChipsParser::ANDContext *>(ctx))
        return "chips_bool";
    if (auto *lt = dynamic_cast<ChipsParser::LTContext *>(ctx))
        return "chips_bool";
    if (auto *leq = dynamic_cast<ChipsParser::LEQContext *>(ctx))
        return "chips_bool";
    if (auto *neq = dynamic_cast<ChipsParser::NEQContext *>(ctx))
        return "chips_bool";
    if (auto *eq = dynamic_cast<ChipsParser::EQContext *>(ctx))
        return "chips_bool";

    if (auto *pass0 = dynamic_cast<ChipsParser::PassExpr0Context *>(ctx))
        return chipsTypeFor(pass0->expr0());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::Expr0Context *ctx)
{
    if (auto *sub = dynamic_cast<ChipsParser::SUBContext *>(ctx))
        return chipsTypeFor(sub->expr01());

    if (auto *plus = dynamic_cast<ChipsParser::PLUSContext *>(ctx))
        return chipsTypeFor(plus->expr01());

    if (auto *pass01 = dynamic_cast<ChipsParser::PassExpr01Context *>(ctx))
        return chipsTypeFor(pass01->expr01());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::Expr01Context *ctx)
{
    if (auto *neg = dynamic_cast<ChipsParser::NegateContext *>(ctx))
        return chipsTypeFor(neg->expr1());

    if (auto *pass1 = dynamic_cast<ChipsParser::PassExpr1Context *>(ctx))
        return chipsTypeFor(pass1->expr1());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::Expr1Context *ctx)
{
    if (auto *div = dynamic_cast<ChipsParser::DIVContext *>(ctx))
        return chipsTypeFor(div->expr2());

    if (auto *notexpr = dynamic_cast<ChipsParser::NOTContext *>(ctx))
        return "chips_bool";

    if (auto *mod = dynamic_cast<ChipsParser::MODContext *>(ctx))
        return chipsTypeFor(mod->expr2());

    if (auto *mult = dynamic_cast<ChipsParser::MULTContext *>(ctx))
        return chipsTypeFor(mult->expr2());

    if (auto *pass2 = dynamic_cast<ChipsParser::PassExpr2Context *>(ctx))
        return chipsTypeFor(pass2->expr2());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::Expr2Context *ctx)
{
    if (auto *casting = dynamic_cast<ChipsParser::CastAsContext *>(ctx))
        return "chips_" + casting->cast()->df_type()->getText();

    if (auto *fctcall = dynamic_cast<ChipsParser::FunctionContext *>(ctx))
    {
        const auto &args = fctcall->expr();
        const std::string firstArgType = args.empty() ? std::string{} : chipsTypeFor(args.front());
        return runtimeFunctionReturnType(runtimeFunctionName(fctcall->IDENTIFIER()->getText(), firstArgType));
    }

    if (dynamic_cast<ChipsParser::BoolLiteralContext *>(ctx))
        return "chips_bool";

    if (dynamic_cast<ChipsParser::FloatLiteralContext *>(ctx))
        return "chips_float";

    if (dynamic_cast<ChipsParser::IntLiteralContext *>(ctx))
        return "chips_int";

    if (auto *variable = dynamic_cast<ChipsParser::VarContext *>(ctx))
    {
        std::string type;
        if (lookupVarType(resolveVariable(variable->IDENTIFIER()->getText(), variable).base, type))
            return type;
        return "chips_any";
    }

    if (auto *ctxvar = dynamic_cast<ChipsParser::VarContextContext *>(ctx))
    {
        std::string type;
        if (lookupVarType(ctxvar->IDENTIFIER()->getText(), type))
            return type;
        return "chips_any";
    }

    if (auto *parens = dynamic_cast<ChipsParser::ParensContext *>(ctx))
        return chipsTypeFor(parens->expr());

    return "/* unknown type */";
}

std::string CodeGenListener::joinSortedByName(std::vector<std::pair<std::string, std::string>> namedDecls)
{
    std::sort(namedDecls.begin(), namedDecls.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });
    std::string out;
    for (const auto &[name, decl] : namedDecls)
    {
        if (!out.empty())
            out += ", ";
        out += decl;
    }
    return out;
}

std::string CodeGenListener::translateParams(const std::vector<ChipsParser::Df_parameter_declContext *> &params)
{
    std::vector<std::pair<std::string, std::string>> decls;
    for (auto *p : params)
    {
        const std::string name = p->IDENTIFIER()->getText();
        decls.emplace_back(name, "[[maybe_unused]] " + dfTypeName(p->df_type()) + "& " + name + "_in");
    }
    return joinSortedByName(decls);
}

std::string CodeGenListener::translateParams(const std::vector<ChipsParser::Pdf_parameter_declContext *> &params)
{
    std::vector<std::pair<std::string, std::string>> decls;
    for (auto *p : params)
    {
        const std::string name = p->IDENTIFIER()->getText();
        decls.emplace_back(name, "[[maybe_unused]] " + dfTypeName(pdfParameterType(p)) + "& " + name + "_in");
    }
    return joinSortedByName(decls);
}

std::string CodeGenListener::translateContextualParams()
{
    std::vector<std::pair<std::string, std::string>> decls;
    const auto it = fn_contextuals_.find(current_def);
    if (it != fn_contextuals_.end())
        for (const auto &[name, type] : it->second)
            decls.emplace_back(name, "[[maybe_unused]] " + type + "& " + name + "_ctx");
    return joinSortedByName(decls);
}
std::string CodeGenListener::translateOutputs(const std::vector<ChipsParser::Named_outputContext *> &outputs)
{
    std::vector<std::pair<std::string, std::string>> decls;
    for (auto *o : outputs)
    {
        const std::string name = o->IDENTIFIER()->getText();
        decls.emplace_back(name, "[[maybe_unused]] " + chipsTypeFor(o->expr(0)) + "& " + name + "_out");
    }
    return joinSortedByName(decls);
}

std::string CodeGenListener::translateOutputs(const std::vector<ChipsParser::P_named_outputContext *> &outputs)
{
    std::vector<std::pair<std::string, std::string>> decls;
    for (auto *o : outputs)
    {
        std::string name;
        ChipsParser::ExprContext *firstExpr = nullptr;

        if (auto *actuator = dynamic_cast<ChipsParser::ActuatorOutputContext *>(o))
        {
            name = actuator->IDENTIFIER()->getText();
            firstExpr = actuator->expr(0);
        }
        else if (auto *fctOut = dynamic_cast<ChipsParser::FunctionOutputContext *>(o))
        {
            auto *namedOut = fctOut->named_output();
            name = namedOut->IDENTIFIER()->getText();
            firstExpr = namedOut->expr(0);
        }

        decls.emplace_back(name, "[[maybe_unused]] " + chipsTypeFor(firstExpr) + "& " + name + "_out");
    }
    return joinSortedByName(decls);
}

std::string CodeGenListener::outputText(){

    std::string pad(4, ' ');
    std::string out{};

    if (std::holds_alternative<ChipsParser::L_function_defContext*>(current_def))
    {
        for(auto *output : std::get<ChipsParser::L_function_defContext*>(current_def)->named_output())
        {
            out += statementGuard(output, 4, sourceText(output)) + pad + "chips_reset(" + output->IDENTIFIER()->getText() + "_out, " + translateExpr(output->expr()[0]) + ");\n";
        }
    }
    if (std::holds_alternative<ChipsParser::P_function_defContext*>(current_def))
    {
        for(auto *output : std::get<ChipsParser::P_function_defContext*>(current_def)->p_named_output())
        {
            ChipsParser::ExprContext *firstExpr = nullptr;

            if (auto *actuator = dynamic_cast<ChipsParser::ActuatorOutputContext *>(output))
            {
                firstExpr = actuator->expr(0);
                out += statementGuard(actuator, 4, sourceText(actuator)) + pad + "chips_reset(" + actuator->IDENTIFIER()->getText() + "_out, " + translateExpr(firstExpr) + ");\n";
            }
            else if (auto *fctOut = dynamic_cast<ChipsParser::FunctionOutputContext *>(output))
            {
                auto *namedOut = fctOut->named_output();
                firstExpr = namedOut->expr(0);
                out += statementGuard(namedOut, 4, sourceText(namedOut)) + pad + "chips_reset(" + namedOut->IDENTIFIER()->getText() + "_out, " + translateExpr(firstExpr) + ");\n";
            }
        }
    }
    return out;
}

void CodeGenListener::emitFunction(const std::string &funcName, const std::vector<std::string> &signatureParts, const std::string &body)
{
    std::string signature;
    for (const auto &part : signatureParts)
    {
        if (part.empty())
            continue;
        if (!signature.empty())
            signature += ", ";
        signature += part;
    }

    header_out_ << "void " << funcName << "(" << signature << ");\n\n";
    source_out_ << "void " << funcName << "(" << signature << ")\n{\n";
    source_out_ << "    chips_diag::function_scope chips_function_scope_guard;\n";
    source_out_ << body;
    source_out_ << "}\n\n";
}
void CodeGenListener::collectContextualInits(const std::string &defName, ChipsParser::With_sectionContext *withSection)
{
    if (!withSection)
        return;
    for (auto *stmt : withSection->with_statement())
    {
        auto *decl = dynamic_cast<ChipsParser::ContextualDeclarationContext *>(stmt);
        if (!decl)
            continue;
        const std::string key = defName + "." + decl->IDENTIFIER()->getText();
        const bool duplicate = std::any_of(contextualInits_.begin(), contextualInits_.end(),
            [&](const ContextualInit &c) { return c.key == key; });
        if (duplicate)
            fail(decl, "contextual variable '" + decl->IDENTIFIER()->getText() + "' is declared twice in '" + defName + "'");
        contextualInits_.push_back({key, decl});
    }
}

bool CodeGenListener::referencesVariables(antlr4::tree::ParseTree *node)
{
    if (dynamic_cast<ChipsParser::VarContext *>(node) || dynamic_cast<ChipsParser::VarContextContext *>(node))
        return true;
    for (auto *child : node->children)
        if (referencesVariables(child))
            return true;
    return false;
}

void CodeGenListener::emitContextualInitializers()
{
    struct TypeInfo
    {
        std::string chipsName;
        std::string nativeName;
        std::string defaultValue;
    };
    static const std::vector<std::pair<std::string, TypeInfo>> types{
        {"int", {"chips_int", "int", "0"}},
        {"float", {"chips_float", "double", "0.0"}},
        {"bool", {"chips_bool", "bool", "false"}}};

    for (const auto &[typeName, info] : types)
    {
        const std::string signature = info.chipsName + " " + typeName + "_init_ctx(const std::string &ctx_name)";
        header_out_ << signature << ";\n\n";
        source_out_ << signature << "\n{\n";

        for (const auto &init : contextualInits_)
        {
            if (init.decl->df_type()->getText() != typeName)
                continue;

            std::string dims;
            for (auto *dimExpr : init.decl->suffixes()->expr())
            {
                if (referencesVariables(dimExpr))
                    fail(dimExpr, "the dimensions of contextual variable '" + init.key + "' must be constant expressions");
                dims += (dims.empty() ? "" : ", ") + translateExpr(dimExpr);
            }

            source_out_ << "    if (ctx_name == \"" << init.key << "\")\n    {\n";
            source_out_ << "        " << info.chipsName << " value = chips_make_shaped<" << info.nativeName << ">("
                        << info.defaultValue << ", {" << dims << "});\n";
            if (auto *initExpr = init.decl->expr())
            {
                if (referencesVariables(initExpr))
                    fail(initExpr, "the initial value of contextual variable '" + init.key + "' must be a constant expression");
                source_out_ << "        chips_fill_from(value, " << translateExpr(initExpr) << ");\n";
            }
            source_out_ << "        return value;\n    }\n";
        }

        source_out_ << "    throw std::invalid_argument(\"" << typeName
                    << "_init_ctx: unknown contextual variable '\" + ctx_name + \"'\");\n}\n\n";
    }
}

void CodeGenListener::exitProgram(ChipsParser::ProgramContext *)
{
    emitContextualInitializers();
}

void CodeGenListener::enterProgram(ChipsParser::ProgramContext *ctx)
{
    const std::string sourceFile = sourcePath_.empty() ? std::string("<unknown file>") : sourcePath_;
    source_out_ << "const char *const chips_diag::source_file = \"" << sourceFile << "\";\n\n";
    const auto segments = sourceSegments_.empty()
        ? std::vector<std::pair<int, std::string>>{{1, sourceFile}}
        : sourceSegments_;
    source_out_ << "const chips_diag::source_segment chips_diag::source_segments[] = {";
    for (std::size_t i = 0; i < segments.size(); ++i)
        source_out_ << (i ? ", " : "") << "{" << segments[i].first << ", \"" << segments[i].second << "\"}";
    source_out_ << "};\n";
    source_out_ << "const std::size_t chips_diag::source_segment_count = " << segments.size() << ";\n\n";
    header_out_ << "constexpr int CHIPS_MAX_TICKS = " << maxTicks_ << ";\n\n";
    source_out_ << "const char *const chips_probe_dir = \"" << escapeCString(probeDir_) << "\";\n\n";
    header_out_ << "inline int chips_max_ticks()\n{\n    return CHIPS_MAX_TICKS;\n}\n\n";
    for (auto *preamble : ctx->preamble())
    {
        if (auto *objDef = dynamic_cast<ChipsParser::ObjectDefinitionContext *>(preamble))
        {
            registerChannels(ObjectType{objDef->object_def()});
            registerContextualVars(ObjectType{objDef->object_def()});
            collectContextualInits(objDef->object_def()->IDENTIFIER()->getText(), objDef->object_def()->with_section());
        }
        else if (auto *fctDef = dynamic_cast<ChipsParser::FunctionDefinitionContext *>(preamble))
        {
            if (auto *phys = dynamic_cast<ChipsParser::PhysicalDefinitionContext *>(fctDef->function_def()))
            {
                registerChannels(ObjectType{phys->p_function_def()});
                registerContextualVars(ObjectType{phys->p_function_def()});
                collectContextualInits(phys->p_function_def()->IDENTIFIER()->getText(), phys->p_function_def()->with_section());
            }
        }
    }
}

void CodeGenListener::exitL_function_def(ChipsParser::L_function_defContext *ctx)
{
    current_def = ctx;
    const std::string name = ctx->IDENTIFIER()->getText();
    computeFunctionContextuals(ctx, nullptr);

    std::string initBody = translateFromFileReads(ctx->init_section(), "init_" + name, 4);
    initBody += translateStatements(ctx->init_section()->statement(), 4, false);
    std::string thenBody = translateFromFileReads(ctx->then_section(), "then_" + name, 4);
    thenBody += translateStatements(ctx->then_section()->statement(), 4, true) + outputText();

    const std::vector<std::string> signature{
        translateParams(ctx->df_parameter_decl()),
        translateContextualParams(),
        dico.serializeL(ctx, "_inner"),
        translateOutputs(ctx->named_output()),
        probeParams(ctx)};

    emitFunction("init_" + name, signature, initBody);
    emitFunction("then_" + name, signature, thenBody);
    emitDefaults(name, translateParams(ctx->df_parameter_decl()), ctx->df_parameter_decl());
}
void CodeGenListener::exitP_function_def(ChipsParser::P_function_defContext *ctx)
{
    current_def = ctx;
    const std::string name = ctx->IDENTIFIER()->getText();
    rejectProbes(ctx->with_section());
    registerChannels(ObjectType{ctx});
    registerContextualVars(ObjectType{ctx});
    const ObjectType ownKey{ctx};
    computeFunctionContextuals(ctx, &ownKey);

    const std::string initBody = translateStatements(ctx->init_section()->statement(), 4, false);
    const std::string thenBody = translateStatements(ctx->then_section()->statement(), 4, true) + outputText();

    const std::vector<std::string> signature{
        translateParams(ctx->pdf_parameter_decl()),
        translateContextualParams(),
        dico.serializeP(ctx, "_inner"),
        translateOutputs(ctx->p_named_output()),
        probeParams(ctx)};

    emitFunction("init_" + name, signature, initBody);
    emitFunction("then_" + name, signature, thenBody);
    emitDefaults(name, translateParams(ctx->pdf_parameter_decl()), ctx->pdf_parameter_decl());
}

template <typename ParamCtx>
void CodeGenListener::emitDefaults(const std::string &name, const std::string &signature, const std::vector<ParamCtx *> &params)
{
    std::vector<ParamCtx *> defaulted;
    for (auto *p : params)
        if (p->expr())
            defaulted.push_back(p);
    if (defaulted.empty())
        return;
    std::sort(defaulted.begin(), defaulted.end(),
        [](ParamCtx *a, ParamCtx *b) { return a->IDENTIFIER()->getText() < b->IDENTIFIER()->getText(); });

    std::string body;
    for (auto *p : defaulted)
        body += statementGuard(p, 4, sourceText(p)) + "    " + p->IDENTIFIER()->getText() + "_in = " + translateExpr(p->expr()) + ";\n";
    emitFunction("defaults_" + name, {signature}, body);
}

// ---------- Collective function definition relative ----------

bool CodeGenListener::isSpreadOp(ChipsParser::Collective_op_defContext *ctx) const
{
    return ctx->c_signature()->c_keywords()->SPREAD_KW() != nullptr;
}

const std::set<std::pair<std::string, std::string>> *CodeGenListener::findContextualVarsForSupportName(const std::string &name) const
{
    for (const auto &[key, vars] : ctx_vars_)
    {
        const std::string keyName = std::visit(
            [](auto *ctx) -> std::string { return ctx->IDENTIFIER()->getText(); },
            key);

        if (keyName == name)
            return &vars;
    }
    return nullptr;
}

std::string CodeGenListener::translateCStatements(const std::vector<ChipsParser::C_statementContext *> &statements, int indent)
{
    std::ostringstream oss;
    for (auto *stmt : statements)
        oss << translateCStatement(stmt, indent);
    return oss.str();
}

std::string CodeGenListener::translateCStatementBody(ChipsParser::C_statementContext *stmt, int indent)
{

    if (auto *loop = dynamic_cast<ChipsParser::CollectiveLoopStatementContext *>(stmt))
        return translateCLoop(loop->c_loop_statement(), indent);

    if (auto *ifElse = dynamic_cast<ChipsParser::CollectiveIfElseStatementContext *>(stmt))
        return translateCIfElse(ifElse->c_if_else_statement(), indent);

    if (auto *ifOnly = dynamic_cast<ChipsParser::CollectiveIfStatementContext *>(stmt))
        return translateCIf(ifOnly->c_if_statement(), indent);

    if (auto *decl = dynamic_cast<ChipsParser::CollectiveVariableDeclarationContext *>(stmt))
        return translateCDecl(decl->cdf_full_declaration(), indent);

    if (auto *assign = dynamic_cast<ChipsParser::CollectiveAssignmentContext *>(stmt))
        return translateCAssignment(assign, indent);

    if (auto *assign = dynamic_cast<ChipsParser::ContextualAssignmentContext *>(stmt))
        return translateCContextualAssignment(assign, indent);

    // std::string pad(indent, ' ');
    // std::string text("");
    // antlr4::misc::Interval interval = stmt->getSourceInterval();
    // for (int i = interval.a; i <= interval.b; i++)
    // {
    //     text += tokens_.get(i)->getText();
    // }
    // std::cout << "unhandled: " << text << std::endl;
    // std::cout << "(it has been copied verbatim)" << std::endl;
    // return pad + text + "\n";

    fail(stmt, "unsupported statement in collective definition '" + currentDefName() + "': " + sourceText(stmt));
}

std::string CodeGenListener::translateCLoop(ChipsParser::C_loop_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::string varName = ctx->IDENTIFIER()->getText();
    auto *loopIn = ctx->c_loop_in();
    std::string source = loopIn->IDENTIFIER()->getText();

    std::ostringstream oss;

    if (loopIn->c_expr().empty())
    {
        for (auto *idx : loopIn->c_suffixes()->c_stopless_expr())
        {
            source += "[" + translateCStoplessExpr(idx) + "]";
        }

        oss << pad << "for (auto " << varName << " : " << source << ")\n";
        oss << pad << "{\n";
        oss << translateCStatements(ctx->c_statement(), indent + 4);
        oss << pad << "}\n";
    }
    else
    {
        std::string argList;
        auto args = loopIn->c_expr();
        for (size_t i = 0; i < args.size(); ++i)
        {
            if (i)
                argList += ", ";
            argList += tokens_.getText(args[i]);
        }

        std::string genVar = varName;
        std::string indices("");
        for (auto *idx : loopIn->c_suffixes()->c_stopless_expr())
        {
            indices += "[" + tokens_.getText(idx) + "]";
        }

        std::string iterableName = generateUniqueiterableName(vars_for_def_[current_def]);
        storeVar(current_def,genVar,"chips_int");

        oss << pad << "{\n";
        oss << pad << "    auto " << iterableName << " = " << source << "(" << argList << ")" + indices + ";\n";
        oss << pad << "    for(chips_int "+genVar+"{0}; "+genVar+" < " + iterableName + ".size(); "+genVar+" = "+genVar+"+chips_int{1}) {\n";
        oss << translateCStatements(ctx->c_statement(), indent + 8);
        oss << pad << "    }\n";
        oss << pad << "}\n";
    }

    return oss.str();
}

std::string CodeGenListener::translateCIf(ChipsParser::C_if_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::string cond = translateCExpr(ctx->c_expr());

    std::ostringstream oss;
    oss << pad << "if (" << cond << ")\n";
    oss << pad << "{\n";
    oss << translateCStatements(ctx->c_statement(), indent + 4);
    oss << pad << "}\n";
    return oss.str();
}

std::string CodeGenListener::translateCIfElse(ChipsParser::C_if_else_statementContext *ctx, int indent)
{
    std::string pad(indent, ' ');

    std::ostringstream oss;
    oss << translateCIf(ctx->c_if_statement(), indent);
    oss << pad << "else\n";
    oss << pad << "{\n";
    oss << translateCStatements(ctx->c_statement(), indent + 4);
    oss << pad << "}\n";
    return oss.str();
}

std::string CodeGenListener::translateCDecl(ChipsParser::Cdf_full_declarationContext *ctx, int indent)
{
    std::string chipsType = chipsTypeFor(ctx->df_type());
    std::string varName = ctx->IDENTIFIER()->getText();
    std::string pad(indent, ' ');

    auto *cctx = std::get<ChipsParser::Collective_op_defContext*>(current_def);
    storeVar(cctx, varName, chipsType);

    std::vector<std::string> dims;
    if (auto *suffixes = ctx->c_suffixes())
        for (auto *e : suffixes->c_stopless_expr())
            dims.push_back(translateCStoplessExpr(e));

    std::string out = pad + chipsType + " " + varName + " = " + shapedValue(chipsType, dims) + ";\n";
    if (ctx->ASSIGN())
        out += pad + varName + " = " + translateCExpr(ctx->c_expr()) + ";\n";
    return out;
}
std::string CodeGenListener::translateCAssignment(ChipsParser::CollectiveAssignmentContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::string varName = ctx->IDENTIFIER()->getText();
    auto varmap = vars_for_def_[std::get<ChipsParser::Collective_op_defContext*>(current_def)];
    if (varmap.count(varName) == 0)
    {
        varName = std::string("_accumulator.")+varName;
    }
    std::string lhs = varName + translateCLhsSuffixes(ctx->c_suffixes());

    if (dynamic_cast<ChipsParser::StopContext *>(ctx->c_expr()))
        return pad + varName + ".stopFlag = true;\n";

    std::string rhs = translateCExpr(ctx->c_expr());
    return pad + lhs + " = " + rhs + ";\n";
}

std::string CodeGenListener::translateCContextualAssignment(ChipsParser::ContextualAssignmentContext *ctx, int)
{
    fail(ctx,
        "contextual variable '" + ctx->IDENTIFIER()->getText() + "' is assigned in collective definition '" +
        collectiveFunctionName(std::get<ChipsParser::Collective_op_defContext*>(current_def)) +
        "', but collective functions only have read access to contextual variables");
}

std::string CodeGenListener::translateCSuffixes(ChipsParser::C_suffixesContext *s)
{
    std::vector<std::string> dimExprs;
    for (auto *e : s->c_stopless_expr())
    {
        dimExprs.emplace_back(translateCStoplessExpr(e));
    }

    std::ostringstream oss;
    if (dimExprs.size() != 0)
    {
        for (size_t i = 0; i < dimExprs.size(); ++i)
        {
            oss << '[' << dimExprs[i] << ']';
        }
        oss << ".to_chips()";
    }
    return oss.str();
}

std::string CodeGenListener::translateCFunctionCall(ChipsParser::FunctionCallContext *ctx)
{
    const auto &args = ctx->c_expr();
    const std::string firstArgType = args.empty() ? std::string{} : chipsTypeFor(args.front());

    std::ostringstream out;
    out << runtimeFunctionName(ctx->IDENTIFIER()->getText(), firstArgType) << '(';

    for (size_t i = 0; i < args.size(); ++i)
    {
        out << translateCExpr(args[i]);
        if (i + 1 < args.size())
            out << ", ";
    }
    out << ')';
    return out.str();
}

std::string CodeGenListener::translateCCast(ChipsParser::C_castContext *ctx)
{
    return "static_cast<chips_" + ctx->df_type()->getText() + ">(" + translateCStoplessExpr(ctx->c_stopless_expr()) + ")";
}

std::string CodeGenListener::translateCExpr(ChipsParser::C_exprContext *ctx)
{
    if (auto *stopless = dynamic_cast<ChipsParser::CStoplessExpressionContext *>(ctx))
        return translateCStoplessExpr(stopless->c_stopless_expr());

    if (dynamic_cast<ChipsParser::StopContext *>(ctx))
        return "[]{ chips_bool s; s.stopFlag = true; return s; }()";

    fail(ctx, "unsupported collective expression '" + sourceText(ctx) + "'");
}

std::string CodeGenListener::translateCStoplessExpr(ChipsParser::C_stopless_exprContext *ctx)
{
    if (auto *lt = dynamic_cast<ChipsParser::CLTContext *>(ctx))
        return translateCStoplessExpr0(lt->c_stopless_expr0()) + " < " + translateCStoplessExpr(lt->c_stopless_expr());

    if (auto *gt = dynamic_cast<ChipsParser::CGTContext *>(ctx))
        return translateCStoplessExpr0(gt->c_stopless_expr0()) + " > " + translateCStoplessExpr(gt->c_stopless_expr());

    if (auto *leq = dynamic_cast<ChipsParser::CLEQContext *>(ctx))
        return translateCStoplessExpr0(leq->c_stopless_expr0()) + " <= " + translateCStoplessExpr(leq->c_stopless_expr());

    if (auto *geq = dynamic_cast<ChipsParser::CGEQContext *>(ctx))
        return translateCStoplessExpr0(geq->c_stopless_expr0()) + " >= " + translateCStoplessExpr(geq->c_stopless_expr());

    if (auto *neq = dynamic_cast<ChipsParser::CNEQContext *>(ctx))
        return translateCStoplessExpr0(neq->c_stopless_expr0()) + " != " + translateCStoplessExpr(neq->c_stopless_expr());

    if (auto *eq = dynamic_cast<ChipsParser::CEQContext *>(ctx))
        return translateCStoplessExpr0(eq->c_stopless_expr0()) + " == " + translateCStoplessExpr(eq->c_stopless_expr());

    if (auto *andctx = dynamic_cast<ChipsParser::CANDContext *>(ctx))
        return translateCStoplessExpr0(andctx->c_stopless_expr0()) + " && " + translateCStoplessExpr(andctx->c_stopless_expr());

    if (auto *orctx = dynamic_cast<ChipsParser::CORContext *>(ctx))
        return translateCStoplessExpr0(orctx->c_stopless_expr0()) + " || " + translateCStoplessExpr(orctx->c_stopless_expr());

    if (auto *pass0 = dynamic_cast<ChipsParser::PassCExpr0Context *>(ctx))
        return translateCStoplessExpr0(pass0->c_stopless_expr0());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateCStoplessExpr0(ChipsParser::C_stopless_expr0Context *ctx)
{
    if (auto *sub = dynamic_cast<ChipsParser::CSUBContext *>(ctx))
        return translateCStoplessExpr01(sub->c_stopless_expr01()) + " - " + translateCStoplessExpr0(sub->c_stopless_expr0());

    if (auto *plus = dynamic_cast<ChipsParser::CPLUSContext *>(ctx))
        return translateCStoplessExpr01(plus->c_stopless_expr01()) + " + " + translateCStoplessExpr0(plus->c_stopless_expr0());

    if (auto *pass01 = dynamic_cast<ChipsParser::PassCExpr01Context *>(ctx))
        return translateCStoplessExpr01(pass01->c_stopless_expr01());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateCStoplessExpr01(ChipsParser::C_stopless_expr01Context *ctx)
{
    if (auto *neg = dynamic_cast<ChipsParser::CNegateContext *>(ctx))
        return "-" + translateCStoplessExpr1(neg->c_stopless_expr1());

    if (auto *pass1 = dynamic_cast<ChipsParser::PassCExpr1Context *>(ctx))
        return translateCStoplessExpr1(pass1->c_stopless_expr1());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::translateCStoplessExpr1(ChipsParser::C_stopless_expr1Context *ctx)
{
    if (auto *div = dynamic_cast<ChipsParser::CDIVContext *>(ctx))
        return translateCStoplessExpr2(div->c_stopless_expr2()) + " / " + translateCStoplessExpr1(div->c_stopless_expr1());

    if (auto *notexpr = dynamic_cast<ChipsParser::CNOTContext *>(ctx))
        return "!" + translateCStoplessExpr2(notexpr->c_stopless_expr2());

    if (auto *mod = dynamic_cast<ChipsParser::CMODContext *>(ctx))
        return translateCStoplessExpr2(mod->c_stopless_expr2()) + " % " + translateCStoplessExpr1(mod->c_stopless_expr1());

    if (auto *mult = dynamic_cast<ChipsParser::CMULTContext *>(ctx))
        return translateCStoplessExpr2(mult->c_stopless_expr2()) + " * " + translateCStoplessExpr1(mult->c_stopless_expr1());

    if (auto *pass2 = dynamic_cast<ChipsParser::PassCExpr2Context *>(ctx))
        return translateCStoplessExpr2(pass2->c_stopless_expr2());

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

namespace
{
    // Restores a bool flag to its previous value on scope exit, even if an
    // exception is thrown while the flag is set (e.g. translateCExpr throwing).
    struct ScopedFlag
    {
        bool &flag;
        bool old;
        ScopedFlag(bool &f, bool val) : flag(f), old(f) { flag = val; }
        ~ScopedFlag() { flag = old; }
    };
}


std::string CodeGenListener::translateCStoplessExpr2(ChipsParser::C_stopless_expr2Context *ctx)
{
    if (auto *casting = dynamic_cast<ChipsParser::CCastAsContext *>(ctx))
        return translateCCast(casting->c_cast());

    if (auto *fctcall = dynamic_cast<ChipsParser::FunctionCallContext *>(ctx))
        return translateCFunctionCall(fctcall);

    if (auto *literal = dynamic_cast<ChipsParser::CBOOLContext *>(ctx))
        return "chips_bool{" + literal->BOOL()->getText() + "}";

    if (auto *literal = dynamic_cast<ChipsParser::CFLOATContext *>(ctx))
        return "chips_float{" + literal->FLOAT()->getText() + "}";

    if (auto *literal = dynamic_cast<ChipsParser::CINTContext *>(ctx))
        return "chips_int{" + literal->INT()->getText() + "}";

    if (auto *inp = dynamic_cast<ChipsParser::INPUTContext *>(ctx))
    {
        if (!substituteInputDefaults_)
            return "input";

        const std::string type = inferInputType(inp);
        if (type == "chips_int")
            return "chips_int{0}";
        if (type == "chips_float")
            return "chips_float{.0}";
        if (type == "chips_bool")
            return "chips_bool{false}";
        return "chips_any{}";
    }

    if (auto *variable = dynamic_cast<ChipsParser::CVariableExpressionContext *>(ctx))
    {
        std::string varName = variable->IDENTIFIER()->getText();

        auto varmap = vars_for_def_[std::get<ChipsParser::Collective_op_defContext*>(current_def)];
        if (varmap.count(varName) == 0)
        {
            varName = std::string("_accumulator.")+varName;
        }
        return varName + translateCSuffixes(variable->c_suffixes());
    }
        

    if (auto *ctxvar = dynamic_cast<ChipsParser::CtxVariableExpressionContext *>(ctx))
    {
        const std::string varName = ctxvar->IDENTIFIER()->getText();

        if (std::holds_alternative<ChipsParser::Collective_op_defContext*>(current_def))
        {
            auto *cctx = std::get<ChipsParser::Collective_op_defContext*>(current_def);
            const std::string supportTypeName = cctx->c_signature()->IDENTIFIER(1)->getText();

            const auto *ctxVars = findContextualVarsForSupportName(supportTypeName);
            const bool declared = ctxVars && std::any_of(ctxVars->begin(), ctxVars->end(),
                [&](const std::pair<std::string, std::string> &p) { return p.second == varName; });

            if (!declared)
            {
                fail(ctxvar,
                    "ctx variable '" + varName + "' referenced in collective definition is not "
                    "declared in the with-section of support object/physical function '" + supportTypeName + "'");
            }
        }

        return contextualParamName(varName) + translateCSuffixes(ctxvar->c_suffixes());
    }

    if (auto *accu = dynamic_cast<ChipsParser::ChanneledAccuExpressionContext *>(ctx))
    {
        std::string chanName = accu->IDENTIFIER(0)->getText();
        const std::string fieldName = accu->IDENTIFIER(1)->getText();

        if (std::holds_alternative<ChipsParser::Collective_op_defContext*>(current_def))
        {
            auto *cctx = std::get<ChipsParser::Collective_op_defContext*>(current_def);
            const std::string supportTypeName = cctx->c_signature()->IDENTIFIER(1)->getText();

            if (const auto *chans = findChannelsForObjectName(supportTypeName))
            {
                const bool isDeclaredChannel = std::any_of(chans->begin(), chans->end(),
                    [&](const std::pair<std::string, std::string> &p) { return p.second == chanName; });

                if (isDeclaredChannel)
                    chanName = chanName + "_acc";
            }

            const auto &fields = cctx->c_signature()->cdf_defaulted_decl();
            const bool isField = std::any_of(fields.begin(), fields.end(),
                [&](ChipsParser::Cdf_defaulted_declContext *f) { return f->IDENTIFIER()->getText() == fieldName; });
            if (!isField)
            {
                fail(accu,
                    "'" + accu->IDENTIFIER(0)->getText() + "." + fieldName + "' in collective definition '" +
                    collectiveFunctionName(cctx) + "' refers to an accumulator field '" + fieldName +
                    "' that is not declared in its signature");
            }
        }

        return chanName + "." + fieldName + translateCSuffixes(accu->c_suffixes());
    }

    if (auto *parens = dynamic_cast<ChipsParser::CParenthesisContext *>(ctx))
        return "(" + translateCStoplessExpr(parens->c_stopless_expr()) + ")";

    fail(ctx, "unhandled expression \'" + ctx->getText() + "\'");
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_exprContext *ctx)
{
    if (auto *stopless = dynamic_cast<ChipsParser::CStoplessExpressionContext *>(ctx))
        return chipsTypeFor(stopless->c_stopless_expr());

    if (dynamic_cast<ChipsParser::StopContext *>(ctx))
        return "chips_bool";

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_stopless_exprContext *ctx)
{
    if (dynamic_cast<ChipsParser::CLTContext *>(ctx))  return "chips_bool";
    if (dynamic_cast<ChipsParser::CGTContext *>(ctx))  return "chips_bool";
    if (dynamic_cast<ChipsParser::CLEQContext *>(ctx)) return "chips_bool";
    if (dynamic_cast<ChipsParser::CGEQContext *>(ctx)) return "chips_bool";
    if (dynamic_cast<ChipsParser::CNEQContext *>(ctx)) return "chips_bool";
    if (dynamic_cast<ChipsParser::CEQContext *>(ctx))  return "chips_bool";
    if (dynamic_cast<ChipsParser::CANDContext *>(ctx)) return "chips_bool";
    if (dynamic_cast<ChipsParser::CORContext *>(ctx))  return "chips_bool";

    if (auto *pass0 = dynamic_cast<ChipsParser::PassCExpr0Context *>(ctx))
        return chipsTypeFor(pass0->c_stopless_expr0());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_stopless_expr0Context *ctx)
{
    if (auto *sub = dynamic_cast<ChipsParser::CSUBContext *>(ctx))
        return chipsTypeFor(sub->c_stopless_expr01());

    if (auto *plus = dynamic_cast<ChipsParser::CPLUSContext *>(ctx))
        return chipsTypeFor(plus->c_stopless_expr01());

    if (auto *pass01 = dynamic_cast<ChipsParser::PassCExpr01Context *>(ctx))
        return chipsTypeFor(pass01->c_stopless_expr01());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_stopless_expr01Context *ctx)
{
    if (auto *neg = dynamic_cast<ChipsParser::CNegateContext *>(ctx))
        return chipsTypeFor(neg->c_stopless_expr1());

    if (auto *pass1 = dynamic_cast<ChipsParser::PassCExpr1Context *>(ctx))
        return chipsTypeFor(pass1->c_stopless_expr1());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_stopless_expr1Context *ctx)
{
    if (auto *div = dynamic_cast<ChipsParser::CDIVContext *>(ctx))
        return chipsTypeFor(div->c_stopless_expr2());

    if (dynamic_cast<ChipsParser::CNOTContext *>(ctx))
        return "chips_bool";

    if (auto *mod = dynamic_cast<ChipsParser::CMODContext *>(ctx))
        return chipsTypeFor(mod->c_stopless_expr2());

    if (auto *mult = dynamic_cast<ChipsParser::CMULTContext *>(ctx))
        return chipsTypeFor(mult->c_stopless_expr2());

    if (auto *pass2 = dynamic_cast<ChipsParser::PassCExpr2Context *>(ctx))
        return chipsTypeFor(pass2->c_stopless_expr2());

    return "/* unknown type */";
}

std::string CodeGenListener::chipsTypeFor(ChipsParser::C_stopless_expr2Context *ctx)
{
    if (auto *casting = dynamic_cast<ChipsParser::CCastAsContext *>(ctx))
        return "chips_" + casting->c_cast()->df_type()->getText();

    if (auto *fctcall = dynamic_cast<ChipsParser::FunctionCallContext *>(ctx))
    {
        const auto &args = fctcall->c_expr();
        const std::string firstArgType = args.empty() ? std::string{} : chipsTypeFor(args.front());
        return runtimeFunctionReturnType(runtimeFunctionName(fctcall->IDENTIFIER()->getText(), firstArgType));
    }

    if (dynamic_cast<ChipsParser::CBOOLContext *>(ctx))
        return "chips_bool";

    if (dynamic_cast<ChipsParser::CFLOATContext *>(ctx))
        return "chips_float";

    if (dynamic_cast<ChipsParser::CINTContext *>(ctx))
        return "chips_int";

    if (auto *inp = dynamic_cast<ChipsParser::INPUTContext *>(ctx))
        return inferInputType(inp);

    if (auto *variable = dynamic_cast<ChipsParser::CVariableExpressionContext *>(ctx))
    {
        std::string type;
        if (lookupVarType(variable->IDENTIFIER()->getText(), type))
            return type;
        return "chips_any";
    }

    if (auto *parens = dynamic_cast<ChipsParser::CParenthesisContext *>(ctx))
        return chipsTypeFor(parens->c_stopless_expr());

    if (auto *channeled = dynamic_cast<ChipsParser::ChanneledAccuExpressionContext *>(ctx))
    {
        if (const auto *cctx = std::get_if<ChipsParser::Collective_op_defContext*>(&current_def))
            for (auto *field : (*cctx)->c_signature()->cdf_defaulted_decl())
                if (field->IDENTIFIER()->getText() == channeled->IDENTIFIER(1)->getText())
                    return dfTypeName(field->df_type());
        return "chips_any";
    }

    if (auto *ctxvar = dynamic_cast<ChipsParser::CtxVariableExpressionContext *>(ctx))
    {
        if (const auto *cctx = std::get_if<ChipsParser::Collective_op_defContext*>(&current_def))
            if (const auto *ctxVars = findContextualVarsForSupportName((*cctx)->c_signature()->IDENTIFIER(1)->getText()))
                for (const auto &[type, name] : *ctxVars)
                    if (name == ctxvar->IDENTIFIER()->getText())
                        return type;
        return "chips_any";
    }

    return "/* unknown type */";
}


// ---------- CodeGenListener.cpp ----------

void CodeGenListener::collectInputContexts(antlr4::tree::ParseTree *node, std::vector<ChipsParser::INPUTContext*> &out)
{
    if (auto *inp = dynamic_cast<ChipsParser::INPUTContext *>(node))
        out.push_back(inp);

    for (auto *child : node->children)
        collectInputContexts(child, out);
}


std::string CodeGenListener::inferInputTypeLocal(ChipsParser::INPUTContext *inputCtx)
{
    antlr4::tree::ParseTree *node   = inputCtx;
    antlr4::tree::ParseTree *parent = node->parent;

    while (parent)
    {
        if (auto *op = dynamic_cast<ChipsParser::CMULTContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr2()) == node)
                       ? chipsTypeFor(op->c_stopless_expr1())
                       : chipsTypeFor(op->c_stopless_expr2());

        if (auto *op = dynamic_cast<ChipsParser::CDIVContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr2()) == node)
                       ? chipsTypeFor(op->c_stopless_expr1())
                       : chipsTypeFor(op->c_stopless_expr2());

        if (dynamic_cast<ChipsParser::CMODContext *>(parent))
            return "chips_int";

        if (dynamic_cast<ChipsParser::CNOTContext *>(parent))
            return "chips_bool";

        if (dynamic_cast<ChipsParser::CNegateContext *>(parent))
        {
            node = parent;
            parent = parent->parent;
            continue;
        }

        if (auto *op = dynamic_cast<ChipsParser::CPLUSContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr01()) == node)
                       ? chipsTypeFor(op->c_stopless_expr0())
                       : chipsTypeFor(op->c_stopless_expr01());

        if (auto *op = dynamic_cast<ChipsParser::CSUBContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr01()) == node)
                       ? chipsTypeFor(op->c_stopless_expr0())
                       : chipsTypeFor(op->c_stopless_expr01());

        if (dynamic_cast<ChipsParser::CANDContext *>(parent) || dynamic_cast<ChipsParser::CORContext *>(parent))
            return "chips_bool";

        if (auto *op = dynamic_cast<ChipsParser::CLTContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());
        if (auto *op = dynamic_cast<ChipsParser::CGTContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());
        if (auto *op = dynamic_cast<ChipsParser::CLEQContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());
        if (auto *op = dynamic_cast<ChipsParser::CGEQContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());
        if (auto *op = dynamic_cast<ChipsParser::CNEQContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());
        if (auto *op = dynamic_cast<ChipsParser::CEQContext *>(parent))
            return (static_cast<antlr4::tree::ParseTree*>(op->c_stopless_expr0()) == node)
                       ? chipsTypeFor(op->c_stopless_expr()) : chipsTypeFor(op->c_stopless_expr0());

        if (dynamic_cast<ChipsParser::CParenthesisContext *>(parent)      ||
            dynamic_cast<ChipsParser::PassCExpr2Context *>(parent)        ||
            dynamic_cast<ChipsParser::PassCExpr1Context *>(parent)        ||
            dynamic_cast<ChipsParser::PassCExpr01Context *>(parent)       ||
            dynamic_cast<ChipsParser::PassCExpr0Context *>(parent)        ||
            dynamic_cast<ChipsParser::CStoplessExpressionContext *>(parent))
        {
            node = parent;
            parent = parent->parent;
            continue;
        }

        if (dynamic_cast<ChipsParser::C_suffixesContext *>(parent))
            return "chips_int";

        if (auto *fc = dynamic_cast<ChipsParser::FunctionCallContext *>(parent))
        {
            const std::string fname = fc->IDENTIFIER()->getText();
            if (fname == "ones" || fname == "zeros" || fname == "range")
                return "chips_int";
            return "chips_any";
        }

        if (auto *decl = dynamic_cast<ChipsParser::Cdf_defaulted_declContext *>(parent))
            return chipsTypeFor(decl->df_type());

        if (auto *decl = dynamic_cast<ChipsParser::Cdf_full_declarationContext *>(parent))
            return chipsTypeFor(decl->df_type());

        if (auto *assign = dynamic_cast<ChipsParser::CollectiveAssignmentContext *>(parent))
        {
            std::string type;
            if (lookupVarType(assign->IDENTIFIER()->getText(), type))
                return type;
            return "chips_any";
        }

        if (auto *assign = dynamic_cast<ChipsParser::ContextualAssignmentContext *>(parent))
        {
            std::string type;
            if (lookupVarType(assign->IDENTIFIER()->getText(), type))
                return type;
            return "chips_any";
        }

        if (dynamic_cast<ChipsParser::C_if_statementContext *>(parent))
            return "chips_bool";

        if (dynamic_cast<ChipsParser::C_castContext *>(parent))
            return "chips_any";

        node = parent;
        parent = parent->parent;
    }

    return "chips_any";
}

// Resolves 'input's type across every occurrence within the enclosing
// collective_op_def, since they all denote the same data. Throws if two
// occurrences yield incompatible concrete types; an occurrence inferred as
// chips_any never conflicts and is refined away by any concrete finding.
std::string CodeGenListener::inferInputType(ChipsParser::INPUTContext *inputCtx)
{
    if (!std::holds_alternative<ChipsParser::Collective_op_defContext*>(current_def))
        return inferInputTypeLocal(inputCtx);

    auto *cctx = std::get<ChipsParser::Collective_op_defContext*>(current_def);

    if (auto cached = inputTypeCache_.find(cctx); cached != inputTypeCache_.end())
        return cached->second;

    std::vector<ChipsParser::INPUTContext*> allInputs;
    collectInputContexts(cctx, allInputs);

    std::string resolved = "chips_any";
    for (auto *inp : allInputs)
    {
        const std::string local = inferInputTypeLocal(inp);

        if (local == "chips_any")
            continue;

        if (resolved == "chips_any")
        {
            resolved = local;
        }
        else if (resolved != local)
        {
            fail(inp,
                "conflicting types inferred for 'input' within the same collective "
                "definition: '" + resolved + "' vs '" + local + "'");
        }
    }

    inputTypeCache_[cctx] = resolved;
    return resolved;
}

std::string CodeGenListener::aggregateStructName(const std::vector<ChipsParser::Cdf_defaulted_declContext *> &params)
{
    std::string name = "Aggr";
    for (auto *p : params)
        name += capitalize(p->IDENTIFIER()->getText());
    name += "_t";
    return name;
}

std::string CodeGenListener::aggregateStructDef(const std::vector<ChipsParser::Cdf_defaulted_declContext *> &params)
{
    std::ostringstream oss;
    oss << "struct " << aggregateStructName(params) << "{\n";

    ScopedFlag guard(substituteInputDefaults_, true);
    for (auto *p : params)
    {
        oss << "    " << chipsTypeFor(p->df_type()) << ' ' << p->IDENTIFIER()->getText()
            << '{' << translateCExpr(p->c_expr()) << "};\n";
    }

    oss << "};\n\n";

    oss << "inline std::ostream &operator<<(std::ostream &os, const " << aggregateStructName(params) << " &acc)\n{\n";
    oss << "    os << \"{\"";
    for (std::size_t i = 0; i < params.size(); ++i)
    {
        const std::string field = params[i]->IDENTIFIER()->getText();
        oss << " << \"" << (i ? ", " : "") << field << ": \" << acc." << field;
    }
    oss << " << \"}\";\n";
    oss << "    return os;\n}\n\n";
    return oss.str();
}

void CodeGenListener::emitAggregateStructIfNeeded(ChipsParser::Collective_op_defContext *ctx)
{
    const auto &params = ctx->c_signature()->cdf_defaulted_decl();
    if (params.empty())
        return;

    const std::string name = aggregateStructName(params);
    if (emittedAggrStructs_.count(name))
        return;

    header_out_ << aggregateStructDef(params);
    emittedAggrStructs_.insert(name);
}

void CodeGenListener::registerContextualVars(const ObjectType &key)
{
    ChipsParser::With_sectionContext *withSection = std::visit(
        [](auto *ctx) -> ChipsParser::With_sectionContext*
        {
            return ctx->with_section();
        },
        key);

    if (!withSection)
        return;

    for (auto *stmt : withSection->with_statement())
    {
        auto *ctxDecl = dynamic_cast<ChipsParser::ContextualDeclarationContext *>(stmt);
        if (!ctxDecl)
            continue;

        const std::string type = chipsTypeFor(ctxDecl->df_type());
        const std::string name = ctxDecl->IDENTIFIER()->getText();
        ctx_vars_[key].insert({type, name});
    }
}

void CodeGenListener::registerChannels(const ObjectType &key)
{
    ChipsParser::With_sectionContext *withSection = std::visit(
        [](auto *ctx) -> ChipsParser::With_sectionContext*
        {
            return ctx->with_section();
        },
        key);

    if (!withSection)
        return;

    for (auto *stmt : withSection->with_statement())
    {
        auto *chanDecl = dynamic_cast<ChipsParser::ChannelDeclarationContext *>(stmt);
        if (!chanDecl)
            continue;

        const std::string type = chanDecl->IDENTIFIER(0)->getText();
        const std::string name = chanDecl->IDENTIFIER(1)->getText();
        channels_[key].insert({type, name});
    }
}

void CodeGenListener::exitObject_def(ChipsParser::Object_defContext *ctx)
{
    rejectProbes(ctx->with_section());
    registerChannels(ObjectType{ctx});
    registerContextualVars(ObjectType{ctx});
}

const std::set<std::pair<std::string, std::string>> *CodeGenListener::findChannelsForObjectName(const std::string &name) const
{
    for (const auto &[key, chans] : channels_)
    {
        if (const auto *objCtxPtr = std::get_if<ChipsParser::Object_defContext*>(&key))
        {
            if ((*objCtxPtr)->IDENTIFIER()->getText() == name)
                return &chans;
        }
        if (const auto *objCtxPtr = std::get_if<ChipsParser::P_function_defContext*>(&key))
        {
            if ((*objCtxPtr)->IDENTIFIER()->getText() == name)
                return &chans;
        }
    }
    return nullptr;
}

void CodeGenListener::storeVar(
    DefType ctx,
    const std::string& var_name,
    const std::string& type)
{
    if (var_name.empty()) {
        throw std::invalid_argument("Invalid arguments");
    }
    vars_for_def_[ctx][var_name] = type;
}

std::string CodeGenListener::channelOutputVar(ChipsParser::Collective_op_defContext *ctx, const std::string &chanName)
{
    return chanName + (isSpreadOp(ctx) ? "_acc" : "_up");
}

std::string CodeGenListener::translateCOutputs(ChipsParser::Collective_op_defContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    std::ostringstream oss;

    const auto &sigParams = ctx->c_signature()->cdf_defaulted_decl();
    const std::string supportTypeName = ctx->c_signature()->IDENTIFIER(1)->getText();
    const auto *chans = findChannelsForObjectName(supportTypeName);


    auto emitStopAll = [&](const std::string &targetVar, const std::string &p)
    {
        for (auto *member : sigParams)
            oss << p << targetVar << '.' << member->IDENTIFIER()->getText() << ".stopFlag = true;\n";
    };

    auto emitAssignment = [&](const std::string &targetVar, const std::vector<ChipsParser::C_exprContext*> &exprs)
    {
        const bool isSingleStop = exprs.size() == 1 &&
            dynamic_cast<ChipsParser::StopContext *>(exprs.front());

        if (exprs.size() != sigParams.size() && !isSingleStop)
        {
            fail(exprs.empty() ? static_cast<antlr4::ParserRuleContext *>(ctx) : exprs.front(),
                "output for '" + targetVar + "' provides " + std::to_string(exprs.size()) +
                " expression(s), expected " + std::to_string(sigParams.size()) +
                " (or a single stop) to match the collective signature of " + ctx->c_signature()->IDENTIFIER(0)->getText());
        }

        const std::string inner = pad + "    ";
        std::string anyStopped;
        oss << pad << "{\n";
        for (std::size_t i = 0; i < exprs.size(); ++i)
        {
            const std::string tmp = "_out_" + std::to_string(i);
            oss << statementGuard(exprs[i], indent + 4, sourceText(exprs[i]));
            oss << inner << "auto " << tmp << " = " << translateCExpr(exprs[i]) << ";\n";
            anyStopped += (i ? " || " : "") + tmp + ".stopFlag";
        }
        oss << inner << "if (" << anyStopped << ")\n" << inner << "{\n";
        emitStopAll(targetVar, inner + "    ");
        oss << inner << "}\n";
        if (!isSingleStop)
        {
            oss << inner << "else\n" << inner << "{\n";
            for (std::size_t i = 0; i < exprs.size(); ++i)
                oss << inner << "    " << targetVar << '.' << sigParams[i]->IDENTIFIER()->getText() << " = _out_" << i << ";\n";
            oss << inner << "}\n";
        }
        oss << pad << "}\n";
    };

    std::vector<ChipsParser::C_exprContext*> defaultExprs;
    bool hasDefault = false;
    std::set<std::string> coveredChannels;

    if (auto *defaultOutput = ctx->c_default_output())
    {
        hasDefault = true;
        defaultExprs = defaultOutput->c_expr();
    }

    for (auto *chan : ctx->c_channeled_output())
    {
        const std::string chanName = chan->IDENTIFIER()->getText();

        const bool declared = chans && std::any_of(chans->begin(), chans->end(),
            [&](const std::pair<std::string, std::string> &p) { return p.second == chanName; });

        if (!declared)
        {
            fail(chan,
                "channeled output '" + chanName + "' does not match any channel declared "
                "for support object/physical function '" + supportTypeName + "'");
        }

        coveredChannels.insert(chanName);
        emitAssignment(channelOutputVar(ctx, chanName), chan->c_expr());
    }

    // Any declared channel not explicitly targeted by a #ChanneledOutput
    // falls back to receiving the values specified by the default output.
    if (hasDefault && chans)
    {
        for (const auto &[type, chanName] : *chans)
        {
            if (coveredChannels.count(chanName))
                continue;

            emitAssignment(channelOutputVar(ctx, chanName), defaultExprs);
        }
    }

    return oss.str();
}

std::string CodeGenListener::collectiveFunctionName(ChipsParser::Collective_op_defContext *ctx)
{
    return ctx->c_signature()->IDENTIFIER(0)->getText();
}

void CodeGenListener::collectContextualReferences(antlr4::tree::ParseTree *node, std::set<std::string> &names)
{
    if (auto *ctxvar = dynamic_cast<ChipsParser::CtxVariableExpressionContext *>(node))
        names.insert(ctxvar->IDENTIFIER()->getText());
    for (auto *child : node->children)
        collectContextualReferences(child, names);
}

std::string CodeGenListener::extractParameters(ChipsParser::Collective_op_defContext *ctx)
{
    auto *signature = ctx->c_signature();
    const std::string structName = aggregateStructName(signature->cdf_defaulted_decl());

    std::ostringstream oss;

    storeVar(ctx, "channel_indicator", "chips_int");
    oss << "[[maybe_unused]] chips_int channel_indicator";

    storeVar(ctx, "_accumulator", structName);
    if (isSpreadOp(ctx))
        oss << ", [[maybe_unused]] " << structName << " _accumulator";
    else
        for (const auto &chan : sortedChannelNames(ctx))
            oss << ", [[maybe_unused]] " << structName << "& " << chan << "_up";

    const std::string supportTypeName = signature->IDENTIFIER(1)->getText();

    if (const auto *chans = findChannelsForObjectName(supportTypeName))
    {
        for (const auto &[type, name] : *chans)
        {
            const std::string paramName = name + "_acc";
            storeVar(ctx, paramName, structName);
            oss << ", [[maybe_unused]] " << structName << (isSpreadOp(ctx) ? "& " : " ") << paramName;
        }
    }

    if (const auto *ctxVars = findContextualVarsForSupportName(supportTypeName))
    {
        std::set<std::string> usedNames;
        collectContextualReferences(ctx, usedNames);
        for (const auto &name : usedNames)
        {
            const auto declared = std::find_if(ctxVars->begin(), ctxVars->end(),
                [&](const std::pair<std::string, std::string> &v) { return v.second == name; });
            if (declared == ctxVars->end())
                continue;
            const std::string paramName = contextualParamName(name);
            storeVar(ctx, paramName, declared->first);
            oss << ", [[maybe_unused]] const " << declared->first << "& " << paramName;
        }
    }

    if (!isSpreadOp(ctx))
    {
        std::vector<ChipsParser::INPUTContext*> inputs;
        collectInputContexts(ctx, inputs);

        std::string inputType = "chips_any";
        if (!inputs.empty())
            inputType = inferInputType(inputs.front());

        storeVar(ctx, "input", inputType);
        oss << ", [[maybe_unused]] " << inputType << " input";
    }

    const std::string targetParamName = collectiveFunctionName(ctx) + "_target";
    std::string targetType = chipsTypeFor(ctx->c_expr(0));
    if (targetType == "chips_any")
    {
        const std::string targetText = ctx->c_expr(0)->getText();
        std::vector<antlr4::tree::ParseTree *> pending{ctx};
        while (!pending.empty())
        {
            auto *node = pending.back();
            pending.pop_back();
            if (auto *decl = dynamic_cast<ChipsParser::Cdf_full_declarationContext *>(node))
                if (decl->IDENTIFIER()->getText() == targetText)
                {
                    targetType = dfTypeName(decl->df_type());
                    break;
                }
            for (auto *child : node->children)
                pending.push_back(child);
        }
    }
    storeVar(ctx, targetParamName, targetType);
    oss << ", [[maybe_unused]] " << targetType << "& " << targetParamName;

    return oss.str();
}

std::string CodeGenListener::spreadRootFunction(ChipsParser::Collective_op_defContext *ctx)
{
    const auto &params = ctx->c_signature()->cdf_defaulted_decl();
    const std::string structName = aggregateStructName(params);
    const std::string funcName = collectiveFunctionName(ctx) + "_root";

    std::vector<ChipsParser::INPUTContext*> inputs;
    collectInputContexts(ctx->c_signature(), inputs);
    const std::string inputType = inputs.empty() ? std::string("chips_any") : inferInputType(inputs.front());

    const std::string signature = structName + " " + funcName + "([[maybe_unused]] " + inputType + " input)";
    header_out_ << signature << ";\n\n";

    std::ostringstream oss;
    oss << signature << "\n{\n";
    oss << "    chips_diag::function_scope chips_function_scope_guard;\n";
    oss << accumulatorInitialization(ctx, 4);
    oss << "    return _accumulator;\n}\n\n";
    return oss.str();
}

std::string CodeGenListener::accumulatorInitialization(ChipsParser::Collective_op_defContext *ctx, int indent)
{
    const std::string pad(indent, ' ');
    const auto &params = ctx->c_signature()->cdf_defaulted_decl();
    std::ostringstream oss;
    oss << pad << aggregateStructName(params) << " _accumulator;\n";
    for (auto *p : params)
    {
        oss << pad << "chips_diag::at(" << p->getStart()->getLine() << ", " << p->getStart()->getCharPositionInLine() + 1 << ");\n";
        oss << pad << "_accumulator." << p->IDENTIFIER()->getText() << " = " << translateCExpr(p->c_expr()) << ";\n";
    }
    return oss.str();
}

std::vector<std::string> CodeGenListener::sortedChannelNames(ChipsParser::Collective_op_defContext *ctx) const
{
    std::vector<std::string> names;
    if (const auto *chans = findChannelsForObjectName(ctx->c_signature()->IDENTIFIER(1)->getText()))
        for (const auto &[type, name] : *chans)
            names.push_back(name);
    std::sort(names.begin(), names.end());
    return names;
}

std::string CodeGenListener::translateCTarget(ChipsParser::Collective_op_defContext *ctx, int indent)
{
    std::string pad(indent, ' ');
    const std::string targetParamName = collectiveFunctionName(ctx) + "_target";
    return statementGuard(ctx->c_expr(0), indent, "-> @(" + sourceText(ctx->c_expr(0)) + ")") +
           pad + targetParamName + " = " + translateCExpr(ctx->c_expr(0)) + ";\n";
}

void CodeGenListener::exitCollective_op_def(ChipsParser::Collective_op_defContext *ctx)
{
    current_def = ctx;
    emitAggregateStructIfNeeded(ctx);
    const bool isCollect = !isSpreadOp(ctx);

    const std::string funcName = collectiveFunctionName(ctx);
    const std::string params = extractParameters(ctx);

    header_out_ << "void " << funcName << "(" << params << ");\n\n";
    source_out_ << "void " << funcName << "(" << params << ")\n{\n";
    source_out_ << "    chips_diag::function_scope chips_function_scope_guard;\n";
    if (isCollect)
        source_out_ << accumulatorInitialization(ctx, 4);
    source_out_ << translateCStatements(ctx->c_statement(), 4);
    source_out_ << translateCOutputs(ctx, 4);
    source_out_ << translateCTarget(ctx, 4);
    source_out_ << "}\n\n";
    if (!isCollect && !ctx->c_signature()->cdf_defaulted_decl().empty())
        source_out_ << spreadRootFunction(ctx);
}
