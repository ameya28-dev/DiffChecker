#include "core/languages.hpp"

#include <algorithm>
#include <string>

#include "core/unicode.hpp"

// Lexilla's own list of lexers needs all of them, so name the ones that are used.
extern const Lexilla::LexerModule lmBash, lmBatch, lmCmake, lmCPP, lmCss, lmDart, lmDiff, lmHTML, lmJSON, lmLua, lmMake,
    lmMarkdown, lmPerl, lmPowerShell, lmProps, lmPython, lmR, lmRuby, lmRust, lmSQL, lmTOML, lmXML, lmYAML, lmZig;

namespace {

    using enum TextStyle;
    using Property = Language::Property;
    using Rule     = Language::StyleRule;

    // The numbers are the SCE_ constants in Lexilla's SciLexer.h.
    constexpr Rule kBashRules[]  = {{9, Name}, {10, Name}, {12, String}};
    constexpr Rule kBatchRules[] = {{3, Name}, {4, Directive}};
    constexpr Rule kCmakeRules[] = {{1, Comment}, {2, String}, {3, String}, {4, String}, {5, Keyword}, {6, Name},
        {7, Name}, {9, Keyword}, {10, Keyword}, {11, Keyword}, {12, Keyword}, {13, Name}, {14, Number}};
    constexpr Rule kCppRules[]   = {{16, Name}, {19, Name}};
    constexpr Rule kCssRules[]   = {{1, Keyword}, {2, Name}, {3, Name}, {4, Name}, {6, Name}, {7, Name}, {9, Comment},
          {10, Name}, {11, Directive}, {12, Directive}, {13, String}, {14, String}, {15, Name}, {16, Name}, {17, Name},
          {18, Name}, {19, Name}, {20, Name}, {21, Name}, {22, Directive}, {23, Name}};
    constexpr Rule kDartRules[]  = {{24, Name}, {25, Name}, {26, Name}};
    constexpr Rule kDiffRules[]  = {{2, Keyword}, {3, Keyword}, {4, Directive}};
    constexpr Rule kHtmlRules[]  = {{104, Name}, {123, Name}, {126, Name}};
    constexpr Rule kJsonRules[]  = {{1, Number}, {2, String}, {3, String}, {4, Name}, {5, String}, {6, Comment},
         {7, Comment}, {9, String}, {10, String}, {11, Keyword}, {12, Keyword}};
    constexpr Rule kLuaRules[]   = {{13, Name}, {20, Name}};
    constexpr Rule kMakeRules[]  = {{3, Name}, {5, Keyword}};
    constexpr Rule kMarkdownRules[]   = {{2, Name}, {3, Name}, {4, Name}, {5, Name}, {6, Keyword}, {7, Keyword},
          {8, Keyword}, {9, Keyword}, {10, Keyword}, {11, Keyword}, {13, Directive}, {14, Directive}, {15, Comment},
          {16, Comment}, {17, Directive}, {18, Number}, {19, String}, {20, String}, {21, String}, {22, Directive},
          {23, String}, {24, Name}};
    constexpr Rule kPerlRules[]       = {{3, Comment}, {12, Name}, {13, Name}, {14, Name}, {15, Name}, {31, Comment},
              {43, Name}, {54, Name}, {55, Name}, {57, Name}, {61, Name}, {62, Name}, {64, Name}, {65, Name}, {66, Name}};
    constexpr Rule kPowerShellRules[] = {{1, Comment}, {2, String}, {3, String}, {4, Number}, {5, Name}, {8, Keyword},
        {9, Name}, {10, Name}, {11, Name}, {13, Comment}, {14, String}, {15, String}, {16, Comment}};
    constexpr Rule kPropsRules[]      = {{4, Directive}, {5, Name}};
    constexpr Rule kPythonRules[]     = {{8, Name}, {9, Name}, {14, Name}};
    constexpr Rule kRRules[]          = {{3, Name}};
    constexpr Rule kRubyRules[]       = {
        {3, Comment}, {8, Name}, {9, Name}, {13, Name}, {14, String}, {15, Name}, {16, Name}, {17, Name}, {44, String}};
    constexpr Rule kRustRules[] = {{7, Name}, {8, Name}, {18, Name}};
    constexpr Rule kSqlRules[]  = {{1, Comment}, {2, Comment}, {3, Comment}, {4, Number}, {5, Keyword}, {6, String},
         {7, String}, {13, Comment}, {15, Comment}, {16, Name}, {17, Comment}, {18, Comment}, {23, Name}};
    constexpr Rule kTomlRules[] = {{1, Comment}, {3, Keyword}, {4, Number}, {5, Keyword}, {6, Name}, {9, String},
        {10, String}, {11, String}, {12, String}, {13, String}, {14, Number}, {15, String}};
    constexpr Rule kYamlRules[] = {{2, Name}, {5, Directive}, {6, Directive}};
    constexpr Rule kZigRules[]  = {{11, Name}, {12, Name}, {14, Name}};

    // By default the C++ lexer greys out code that it thinks an #if removes, but it cannot know the real settings.
    constexpr Property kCpp[]          = {{"lexer.cpp.track.preprocessor", "0"}};
    constexpr Property kNoDirectives[] = {{"lexer.cpp.enable.preprocessor", "0"}};
    constexpr Property kGo[]     = {{"lexer.cpp.enable.preprocessor", "0"}, {"lexer.cpp.backquoted.strings", "1"}};
    constexpr Property kScript[] = {
        {"lexer.cpp.enable.preprocessor", "0"}, {"lexer.cpp.backquoted.strings", "2"}, {"lexer.cpp.allow.hashes", "1"}};
    constexpr Property kTripleQuotes[] = {
        {"lexer.cpp.enable.preprocessor", "0"}, {"lexer.cpp.triplequoted.strings", "1"}};
    constexpr Property kCSharp[]   = {{"lexer.cpp.track.preprocessor", "0"}, {"lexer.cpp.triplequoted.strings", "1"}};
    constexpr Property kJson[]     = {{"lexer.json.allow.comments", "1"}};
    constexpr Property kScss[]     = {{"lexer.css.scss.language", "1"}};
    constexpr Property kLess[]     = {{"lexer.css.less.language", "1"}};
    constexpr Property kSql[]      = {{"lexer.sql.backticks.identifier", "1"}};
    constexpr Property kMarkdown[] = {{"lexer.markdown.header.eolfill", "1"}}; // the whole heading, not only the #
    constexpr Property kProps[]    = {{"lexer.props.allow.initial.spaces", "1"}};

    constexpr char kCWords[] =
        "alignas alignof auto break case const constexpr continue default do else enum extern false for goto if inline "
        "nullptr register restrict return sizeof static static_assert struct switch thread_local true typedef typeof "
        "union volatile while _Alignas _Alignof _Atomic _Generic _Noreturn _Static_assert _Thread_local";
    constexpr char kCTypes[] =
        "bool char double float int long short signed unsigned void wchar_t char8_t char16_t char32_t _Bool _Complex "
        "size_t ssize_t ptrdiff_t intptr_t uintptr_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t "
        "FILE NULL";
    constexpr char kCppWords[] =
        "alignas alignof and and_eq asm auto bitand bitor break case catch class co_await co_return co_yield compl "
        "concept const const_cast consteval constexpr constinit continue decltype default delete do dynamic_cast else "
        "enum explicit export extern false final for friend goto if import inline module mutable namespace new "
        "noexcept "
        "not not_eq nullptr operator or or_eq override private protected public register reinterpret_cast requires "
        "return sizeof static static_assert static_cast struct switch template this thread_local throw true try "
        "typedef "
        "typeid typename union using virtual volatile while xor xor_eq";
    constexpr char kCSharpWords[] =
        "abstract add alias and as ascending async await base break by case catch checked class const continue default "
        "delegate descending do else enum equals event explicit extern false field file finally fixed for foreach from "
        "get global goto group if implicit in init interface internal into is join let lock namespace new not null on "
        "operator or orderby out override params partial private protected public readonly record ref remove required "
        "return scoped sealed select set sizeof stackalloc static struct switch this throw true try typeof unchecked "
        "unsafe using value var virtual volatile when where while with yield";
    constexpr char kCSharpTypes[] = "bool byte char decimal double dynamic float int long nint nuint object sbyte "
                                    "short string uint ulong unmanaged ushort void";
    constexpr char kJavaWords[] =
        "abstract assert break case catch class const continue default do else enum exports extends false final "
        "finally "
        "for goto if implements import instanceof interface module native new non-sealed null opens package permits "
        "private protected provides public record requires return sealed static strictfp super switch synchronized "
        "this "
        "throw throws transient true try uses var volatile when while with yield";
    constexpr char kJavaTypes[] = "boolean byte char double float int long short void Boolean Byte Character Double "
                                  "Float Integer Long Object Short String Void";
    constexpr char kJsWords[] = "as async await break case catch class const continue debugger default delete do else "
                                "enum export extends false "
                                "finally for from function get if import in instanceof let new null of return set "
                                "static super switch this throw "
                                "true try typeof undefined using var void while with yield";
    constexpr char kJsTypes[] = "Array BigInt Boolean Date Error Infinity JSON Map Math NaN Number Object Promise "
                                "Proxy Reflect RegExp Set String Symbol WeakMap WeakSet console document globalThis "
                                "window";
    constexpr char kTsWords[] =
        "abstract accessor as asserts async await break case catch class const constructor continue debugger declare "
        "default delete do else enum export extends false finally for from function get if implements import in infer "
        "instanceof interface is keyof let module namespace new null of out override private protected public readonly "
        "require return satisfies set static super switch this throw true try type typeof undefined unique using var "
        "void while with yield";
    constexpr char kTsTypes[] =
        "any bigint boolean never number object string symbol unknown Array BigInt Boolean Date Error Infinity JSON "
        "Map "
        "Math NaN Number Object Omit Partial Pick Promise Proxy Readonly Record Reflect RegExp Required Set String "
        "Symbol WeakMap WeakSet console document globalThis window";
    constexpr char kGoWords[] =
        "break case chan const continue default defer else fallthrough false for func go goto if import interface iota "
        "map nil package range return select struct switch true type var";
    constexpr char kGoTypes[] =
        "any bool byte comparable complex128 complex64 error float32 float64 int int16 int32 int64 int8 rune string "
        "uint "
        "uint16 uint32 uint64 uint8 uintptr append cap clear close complex copy delete imag len make max min new panic "
        "print println real recover";
    constexpr char kKotlinWords[] =
        "abstract actual annotation as break by catch class companion const constructor continue crossinline data do "
        "else enum expect external false final finally for fun get if import in infix init inline inner interface "
        "internal is lateinit noinline null object open operator out override package private protected public reified "
        "return sealed set super suspend tailrec this throw true try typealias typeof val value var vararg when where "
        "while";
    constexpr char kKotlinTypes[] = "Any Array Boolean Byte Char Double Float Int List Long Map MutableList MutableMap "
                                    "MutableSet Nothing Set Short String UByte UInt ULong UShort Unit";
    constexpr char kSwiftWords[] =
        "actor any as associatedtype async await break case catch class continue convenience default defer deinit "
        "didSet "
        "do dynamic else enum extension fallthrough false fileprivate final for func get guard if import in indirect "
        "infix init inout internal is isolated lazy let mutating nil nonisolated nonmutating open operator optional "
        "override postfix precedencegroup prefix private protocol public repeat required rethrows return self Self set "
        "some static struct subscript super switch throw throws true try typealias unowned var weak where while "
        "willSet";
    constexpr char kSwiftTypes[] = "Any AnyObject Array Bool Character Dictionary Double Float Int Int16 Int32 Int64 "
                                   "Int8 Never Optional Result Set String UInt UInt16 UInt32 UInt64 UInt8 Void";
    constexpr char kPhpWords[] =
        "abstract and array as bool break callable case catch class clone const continue declare default do echo else "
        "elseif empty enddeclare endfor endforeach endif endswitch endwhile enum extends false final finally float fn "
        "for "
        "foreach function global goto if implements include include_once instanceof insteadof int interface isset "
        "iterable list match mixed namespace never new null or parent print private protected public readonly require "
        "require_once return self static string switch this throw trait true try unset use var void while xor yield";
    constexpr char kPythonWords[] =
        "False None True and as assert async await break case class continue def del elif else except finally for from "
        "global if import in is lambda match nonlocal not or pass raise return try while with yield";
    constexpr char kPythonNames[] =
        "abs all any bool bytearray bytes callable chr classmethod cls complex dict dir divmod enumerate eval exec "
        "filter float format frozenset getattr hasattr hash hex id input int isinstance issubclass iter len list map "
        "max "
        "memoryview min next object open ord pow print property range repr reversed round self set setattr slice "
        "sorted "
        "staticmethod str sum super tuple type vars zip";
    constexpr char kRubyWords[] =
        "BEGIN END __ENCODING__ __FILE__ __LINE__ alias and attr_accessor attr_reader attr_writer begin break case "
        "class "
        "def defined? do else elsif end ensure extend false for if in include module next nil not or prepend private "
        "protected public raise redo require require_relative rescue retry return self super then true undef unless "
        "until when while yield";
    constexpr char kPerlWords[] =
        "__DATA__ __END__ __FILE__ __LINE__ __PACKAGE__ and bless chomp close cmp defined delete die do each else "
        "elsif "
        "eq eval exists exit for foreach ge given gt if import join keys last le length local lt map my ne next no not "
        "open or our package pop print printf push qw redo ref require return say scalar shift sort splice split "
        "sprintf state sub undef unless unshift until use values wantarray warn when while xor";
    constexpr char kLuaWords[] = "and break do else elseif end false for function global goto if in local nil not or "
                                 "repeat return then true until while";
    constexpr char kLuaNames[] =
        "_ENV _G _VERSION assert collectgarbage coroutine debug dofile error getmetatable io ipairs load loadfile math "
        "next os package pairs pcall print rawequal rawget rawlen rawset require select self setmetatable string table "
        "tonumber tostring type utf8 warn xpcall";
    constexpr char kRustWords[] =
        "as async await break const continue crate dyn else enum extern false fn for gen if impl in let loop match mod "
        "move mut pub ref return self static struct super trait true type union unsafe use where while yield";
    constexpr char kRustTypes[] = "bool char f32 f64 i128 i16 i32 i64 i8 isize str u128 u16 u32 u64 u8 usize Self Arc "
                                  "Box Err HashMap HashSet None "
                                  "Ok Option Rc Result Some String Vec";
    constexpr char kZigWords[] =
        "addrspace align allowzero and anyframe anytype asm break callconv catch comptime const continue defer else "
        "enum "
        "errdefer error export extern false fn for if inline linksection noalias noinline nosuspend null opaque or "
        "orelse packed pub resume return struct suspend switch test threadlocal true try undefined union unreachable "
        "var volatile while";
    constexpr char kZigTypes[] =
        "anyerror anyopaque bool comptime_float comptime_int f128 f16 f32 f64 f80 i128 i16 i32 i64 i8 isize noreturn "
        "type u128 u16 u32 u64 u8 usize void";
    constexpr char kDartWords[] =
        "abstract as assert async await base break case catch class const continue covariant default deferred do else "
        "enum export extends extension external factory false final finally for get hide if implements import in "
        "interface is late library mixin new null of on operator part required rethrow return sealed set show static "
        "super switch sync this throw true try typedef var when while with yield";
    constexpr char kDartTypes[] = "BigInt DateTime Function Future Iterable List Map Never Null Object Set Stream "
                                  "String bool double dynamic int num void";
    constexpr char kRWords[] =
        "FALSE Inf NA NA_character_ NA_complex_ NA_integer_ NA_real_ NULL NaN TRUE break else for "
        "function if in next repeat return while";
    constexpr char kSqlWords[] =
        "add all alter analyze and any as asc begin between by cascade case check collate column commit constraint "
        "create cross current_date current_time current_timestamp cursor database declare default delete desc distinct "
        "drop each else end escape except exec execute exists explain false fetch for foreign from full function grant "
        "group having if ignore in index inner insert intersect into is join key left like limit loop merge natural "
        "not "
        "null of offset on or order outer over partition primary procedure recursive references rename replace return "
        "returning returns revoke right rollback row rows savepoint select set some start table temporary then to top "
        "transaction trigger true truncate union unique update use using values view when where while with";
    constexpr char kSqlTypes[] =
        "bigint binary bit blob bool boolean char character clob date datetime decimal double enum float int integer "
        "interval json jsonb money nchar numeric nvarchar real serial smallint text time timestamp tinyint unsigned "
        "uuid "
        "varbinary varchar varchar2 xml avg cast coalesce count max min nullif sum";
    constexpr char kBashWords[] =
        "alias break builtin case cd command continue declare do done echo elif else esac eval exec exit export false "
        "fi "
        "for function getopts if in local printf pwd read readonly return select set shift shopt source test then time "
        "trap true type typeset ulimit umask unalias unset until wait while";
    constexpr char kPowerShellWords[] =
        "begin break catch class continue data define do dynamicparam else elseif end enum exit filter finally for "
        "foreach from function hidden if in param process return static switch throw trap try until using while";
    constexpr char kBatchWords[] =
        "assoc break call cd chdir cls cmdextversion color copy date defined del dir do echo else endlocal equ erase "
        "errorlevel exist exit for ftype geq goto gtr if in leq lss md mkdir mklink move neq not nul path pause popd "
        "prompt pushd rd rem ren rename rmdir set setlocal shift start time title type ver verify vol";
    constexpr char kCmakeWords[] =
        "add_compile_definitions add_compile_options add_custom_command add_custom_target add_definitions "
        "add_dependencies add_executable add_library add_link_options add_subdirectory add_test block break "
        "cmake_language cmake_minimum_required cmake_parse_arguments cmake_path cmake_policy configure_file continue "
        "else "
        "elseif enable_language enable_testing endblock endforeach endfunction endif endmacro endwhile execute_process "
        "export file find_file find_library find_package find_path find_program foreach function "
        "get_cmake_property get_directory_property get_filename_component get_property get_target_property "
        "get_test_property if include include_directories include_guard install link_directories link_libraries list "
        "macro "
        "mark_as_advanced math message option project return separate_arguments set set_directory_properties "
        "set_property "
        "set_source_files_properties set_target_properties set_tests_properties site_name source_group string "
        "target_compile_definitions target_compile_features target_compile_options target_include_directories "
        "target_link_directories target_link_libraries target_link_options target_precompile_headers target_sources "
        "try_compile try_run unset variable_watch while";
    constexpr char kMakeWords[]    = "define else endef endif export ifdef ifeq ifndef ifneq include override private "
                                     "sinclude undefine unexport vpath -include";
    constexpr char kYamlWords[]    = "true false yes no on off null True False Yes No On Off Null TRUE FALSE NULL";
    constexpr char kDocTypeWords[] = "ATTLIST DOCTYPE ELEMENT ENTITY NOTATION";

    constexpr Language kLanguages[] = {
        {u"Plain text", u"txt text log csv tsv", u""},
        {u"Batch", u"bat cmd", u"", &lmBatch, {kBatchWords}, {}, kBatchRules},
        {u"C", u"c", u"", &lmCPP, {kCWords, kCTypes}, kCpp, kCppRules},
        {u"C++", u"cpp cxx cc c++ h hpp hxx hh h++ inl ipp tpp ixx cppm cu ino", u"", &lmCPP, {kCppWords, kCTypes},
            kCpp, kCppRules},
        {u"C#", u"cs csx", u"", &lmCPP, {kCSharpWords, kCSharpTypes}, kCSharp, kCppRules},
        {u"CMake", u"cmake /cmakelists.txt", u"cmake", &lmCmake, {kCmakeWords}, {}, kCmakeRules},
        {u"CSS", u"css", u"", &lmCss, {}, {}, kCssRules},
        {u"Dart", u"dart", u"dart", &lmDart, {kDartWords, kDartTypes}, {}, kDartRules},
        {u"Diff", u"diff patch", u"", &lmDiff, {}, {}, kDiffRules},
        {u"Go", u"go", u"", &lmCPP, {kGoWords, kGoTypes}, kGo, kCppRules},
        {u"HTML", u"html htm xhtml vue svelte", u"", &lmHTML, {"", kJsWords, "", kPythonWords, kPhpWords}, {},
            kHtmlRules},
        {u"INI", u"ini cfg conf properties editorconfig gitconfig desktop service reg", u"", &lmProps, {}, kProps,
            kPropsRules},
        {u"Java", u"java gradle groovy", u"", &lmCPP, {kJavaWords, kJavaTypes}, kTripleQuotes, kCppRules},
        {u"JavaScript", u"js mjs cjs jsx", u"node nodejs", &lmCPP, {kJsWords, kJsTypes}, kScript, kCppRules},
        {u"JSON", u"json jsonc json5 geojson ipynb webmanifest", u"", &lmJSON, {"false null true"}, kJson, kJsonRules},
        {u"Kotlin", u"kt kts", u"", &lmCPP, {kKotlinWords, kKotlinTypes}, kTripleQuotes, kCppRules},
        {u"Less", u"less", u"", &lmCss, {}, kLess, kCssRules},
        {u"Lua", u"lua", u"lua luajit", &lmLua, {kLuaWords, kLuaNames}, {}, kLuaRules},
        {u"Makefile", u"mk mak make /makefile /gnumakefile", u"make", &lmMake, {kMakeWords}, {}, kMakeRules},
        {u"Markdown", u"md markdown mdx", u"", &lmMarkdown, {}, kMarkdown, kMarkdownRules},
        {u"Perl", u"pl pm t", u"perl", &lmPerl, {kPerlWords}, {}, kPerlRules},
        {u"PHP", u"php phtml", u"php", &lmHTML, {"", kJsWords, "", kPythonWords, kPhpWords}, {}, kHtmlRules},
        {u"PowerShell", u"ps1 psm1 psd1", u"pwsh powershell", &lmPowerShell, {kPowerShellWords}, {}, kPowerShellRules},
        {u"Python", u"py pyw pyi", u"python pypy", &lmPython, {kPythonWords, kPythonNames}, {}, kPythonRules},
        {u"R", u"r", u"rscript", &lmR, {kRWords}, {}, kRRules},
        {u"Ruby", u"rb rake gemspec /gemfile /rakefile", u"ruby", &lmRuby, {kRubyWords}, {}, kRubyRules},
        {u"Rust", u"rs", u"", &lmRust, {kRustWords, kRustTypes}, {}, kRustRules},
        {u"SCSS", u"scss", u"", &lmCss, {}, kScss, kCssRules},
        {u"Shell", u"sh bash zsh ksh bashrc bash_profile zshrc profile", u"sh bash zsh ksh dash", &lmBash, {kBashWords},
            {}, kBashRules},
        {u"SQL", u"sql ddl dml", u"", &lmSQL, {kSqlWords, kSqlTypes}, kSql, kSqlRules},
        {u"Swift", u"swift", u"swift", &lmCPP, {kSwiftWords, kSwiftTypes}, kTripleQuotes, kCppRules},
        {u"TOML", u"toml /cargo.lock /poetry.lock /uv.lock", u"", &lmTOML, {"false inf nan true"}, {}, kTomlRules},
        {u"TypeScript", u"ts tsx mts cts", u"deno bun ts-node tsx", &lmCPP, {kTsWords, kTsTypes}, kScript, kCppRules},
        {u"XML", u"xml xsd xsl xslt svg xaml axaml csproj vcxproj fsproj props targets plist resx manifest", u"",
            &lmXML, {"", "", "", "", ""}, {}, {}},
        {u"YAML", u"yaml yml", u"", &lmYAML, {kYamlWords}, {}, kYamlRules},
        {u"Zig", u"zig zon", u"", &lmZig, {kZigWords, kZigTypes}, {}, kZigRules},
    };

    constexpr size_t kMaxFirstLine = 200, kLinesToRead = 200;

    // Whether `word` is in a list separated by spaces.
    bool contains(std::u16string_view list, const std::u16string_view word) {
        while (!list.empty()) {
            const size_t end = std::min(list.find(u' '), list.size());
            if (list.substr(0, end) == word) {
                return true;
            }
            list.remove_prefix(std::min(end + 1, list.size()));
        }
        return false;
    }

    const Language* findLanguage(const std::u16string_view Language::* const list, const std::u16string_view word) {
        const auto found = std::ranges::find_if(kLanguages, [&](const Language& l) { return contains(l.*list, word); });
        return word.empty() || found == std::end(kLanguages) ? nullptr : &*found;
    }

    const Language* named(const std::u16string_view name) {
        return &*std::ranges::find(kLanguages, name, &Language::name);
    }

    std::u16string_view trimmed(const std::u16string_view s) {
        const size_t begin = s.find_first_not_of(u" \t\xFEFF");
        return begin == std::u16string_view::npos ? std::u16string_view()
                                                  : s.substr(begin, s.find_last_not_of(u" \t") + 1 - begin);
    }

    // For a line such as "#!/usr/bin/env python3".
    const Language* languageOfScript(std::u16string_view line) {
        line.remove_prefix(2);
        std::u16string_view program;
        do {
            line                = trimmed(line);
            const size_t length = std::min(line.find(u' '), line.size());
            program             = line.substr(0, length);
            program.remove_prefix(program.rfind(u'/') + 1); // npos + 1 is 0
            line.remove_prefix(length);
        } while (!line.empty() && (program == u"env" || program.starts_with(u'-')));
        std::u16string name(program.substr(0, program.find_last_not_of(u"0123456789.") + 1));
        toLower(name);
        return findLanguage(&Language::programs, name);
    }

} // namespace

std::span<const Language> allLanguages() {
    return kLanguages;
}

const Language& plainText() {
    return kLanguages[0];
}

const Language* languageOfFile(const std::u16string_view path) {
    std::u16string name(path.substr(path.find_last_of(u"/\\") + 1)); // npos + 1 is 0
    toLower(name);
    if (const Language* const language = findLanguage(&Language::files, u"/" + name)) {
        return language;
    }
    const size_t dot = name.rfind(u'.');
    return dot == std::u16string::npos ? nullptr
                                       : findLanguage(&Language::files, std::u16string_view(name).substr(dot + 1));
}

const Language* languageOfText(const TextLines& text) {
    std::u16string_view first, second; // the first two lines with anything on them
    const int count = std::min(text.count(), static_cast<int>(kLinesToRead));
    for (int i = 0; i < count && second.empty(); ++i) {
        (first.empty() ? first : second) = trimmed(text.line(i));
    }
    if (first.starts_with(u"#!")) {
        return languageOfScript(first);
    }
    std::u16string start(first.substr(0, kMaxFirstLine));
    toLower(start);
    if (start.starts_with(u"<?php")) {
        return named(u"PHP");
    }
    if (start.starts_with(u"<!doctype html") || start.starts_with(u"<html")) {
        return named(u"HTML");
    }
    if (start.starts_with(u"<?xml")) {
        return named(u"XML");
    }
    if (start.starts_with(u"diff --git ") || (first.starts_with(u"--- ") && second.starts_with(u"+++ "))) {
        return named(u"Diff");
    }
    if (first.starts_with(u'{') || first.starts_with(u'[')) {
        const std::u16string_view next = first.size() > 1 ? trimmed(first.substr(1)) : second;
        if (next.starts_with(u'"') || (first[0] == u'[' && next.starts_with(u'{'))) {
            return named(u"JSON");
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::u16string_view line = trimmed(text.line(i));
        if (line.starts_with(u"#include <") || line.starts_with(u"#include \"")) {
            return named(u"C++");
        }
        if ((line.starts_with(u"def ") || line.starts_with(u"class ")) && line.ends_with(u':')) {
            return named(u"Python");
        }
    }
    return nullptr;
}
