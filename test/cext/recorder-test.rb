require "json"
require "open3"
require "tmpdir"
require_relative "../../tools/cext-record"

ROOT = File.expand_path("../..", __dir__)
def check(ok, message)
  raise message unless ok
end
# The bridge scan runs over preprocessed extension tokens, including helper
# functions that Init does not execute.
ids, arities, bridge = CextRecord.scan(<<~C)
  rb_intern("strip"); rb_intern2("split_extra", 5);
  rb_funcallv(obj, id, 2, argv);
  rb_block_call(obj, id, 1, argv, callback, data);
  rb_iv_get(obj, "@flags"); rb_iv_set(obj, "@paths", value);
  rb_ivar_get(obj, rb_intern("@other"));
  rb_intern("@@count");
  rb_const_get(klass, rb_intern("Error"));
  rb_eval_string("ENV['FLAG']");
C
check(ids == %w[@@count @other Error split strip], "bridge literal IDs")
check(CextRecord.scan("rb_class_new_instance_kw(2, args, klass, 1);")[2]["constructors"] == [2], "keyword constructor arity")
ops, _, op_bridge = CextRecord.scan("rb_funcall(obj, minus ? '-' : '+', 1, v); rb_apply(obj, '*', args);")
check(ops == %w[* + -] && op_bridge["operator_ids"], "operator character IDs")
check(CextRecord.scan("ID2SYM('!');")[2]["operator_ids"], "operator ID without a send")
ops, _, op_bridge = CextRecord.scan("rb_funcall(obj, '\\x2b', 1, v); rb_funcallv(obj, '\\055', 1, &v);")
check(ops == %w[+ -] && op_bridge["operator_ids"], "escaped operator character IDs")
check(!CextRecord.scan("c = '\\''; d = '\\0'; e = '\\n'; f = 'ab';")[2]["operator_ids"], "other character literals")
check(arities == [1, 2], "vector/block-call arities")
check(bridge == {"ivars" => %w[@flags @other @paths], "evals" => ["ENV['FLAG']"], "constant_reads" => true, "computed_ids" => false, "spread_sends" => false,
                 "pairs" => [[:var, "id", 2], [:var, "id", 1]],
                 "paths" => ["Error"], "host_open" => []}, "bridge scan operations")
# A send's name and arity are paired: a literal rb_intern, or a variable every
# assignment of which is one (CONST_ID too); any other assignment, or an
# address taken, leaves the send's arity open to every literal name.
_, _, paired = CextRecord.scan(<<~C)
  static ID id_a, id_b, id_c, id_d;
  void init(void) { id_a = rb_intern("alpha"); ((id_b) = rb_intern("beta")); /* CONST_ID, preprocessed */ id_c = rb_intern("gamma"); id_c = other; take(&id_d); }
  VALUE f(VALUE o) { rb_funcall(o, rb_intern("lit"), 0); rb_funcall(o, id_a, 1, o); rb_funcall(o, id_b, 2, o, o);
                     rb_funcall(o, id_c, 3, o, o, o); return rb_funcall(o, pick(), 4, o, o, o, o); }
C
# (a file's static variable is keyed by its file: `<unit>:id_a`)
var = ->(key) { key.is_a?(String) ? key.split(":").last : key }
check(paired["pairs"].map { |pr| pr.map(&var) } == [["lit", 0], [:var, "id_a", 1], [:var, "id_b", 2], [:var, "id_c", 3]], "send name/arity pairs")
check(paired["id_assigns"].transform_keys(&var) == {"id_a" => ["alpha"], "id_b" => ["beta"], "id_c" => ["gamma"]}, "literal ID assignments")
check(paired["id_assigns"].keys.all? { |k| k.include?(":") }, "static IDs keyed by their file")
others = paired["id_other"].map(&var)
check(others.include?("id_c") && others.include?("id_d"), "IDs the scan cannot follow")
check(paired["open_arities"] == [4], "a send of a computed ID leaves its arity open")
# (the bridge's own sends of a comparison's result)
check(CextRecord.scan("rb_cmpint(result, a, b);")[2]["pairs"] == [[">", 1], ["<", 1]], "comparison name/arity pairs")
# A function's own `ID name` is its variable: another function's `name`, of
# another type, assigned anything, does not open its sends (nokogiri's gumbo.c)
_, _, scoped = CextRecord.scan(<<~C)
  VALUE f(VALUE o) { ID name = rb_intern("name"); return rb_funcall(o, name, 0); }
  void g(const char *name) { name = "x"; }
C
check(scoped["pairs"].size == 1 && scoped["id_assigns"].values == [["name"]] && !scoped["id_other"].to_a.include?(scoped["pairs"][0][1]),
      "a function's own ID variable")
# A parameter holds what each caller passes: its sends stay open
_, _, param = CextRecord.scan(<<~C)
  VALUE helper(VALUE obj, ID method) { if (!method) method = rb_intern("fallback"); return rb_funcall(obj, method, 0); }
  VALUE run(VALUE obj) { return helper(obj, rb_intern("actual")); }
C
check(param["id_other"].to_a.include?(param["pairs"].find { |pr| pr[0] == :var }[1]), "an ID parameter is open")
# An address taken in parentheses, and an expression that only starts with a literal, are open too
_, _, open_forms = CextRecord.scan(<<~C)
  static ID id_a, id_b;
  void init(int c) { id_a = rb_intern("a"); take(&(id_a)); id_b = rb_intern("b") ? other() : 0; }
  VALUE f(VALUE o) { rb_funcall(o, id_a, 1, o); return rb_funcall(o, id_b, 2, o, o); }
C
check(%w[id_a id_b].all? { |v| open_forms["id_other"].map(&var).include?(v) }, "&(id) and a partly literal expression open an ID")
# A computed spread send beside other computed sends keeps its stub
both = CextRecord.render({"extension" => "x", "init" => "Init_x", "definitions" => [], "literal_ids" => [], "funcall_arities" => [0], "computed_ids" => true, "computed_spread" => true})
check(both.include?('__cext_stub(7, "", 1)') && both.include?('__cext_stub(5, "", 0)'), "a computed spread stub beside computed sends")
# What the C may hand back (host_facts): closed only where every API function is on the closed list, a
# constant read by a literal name alone, rb_obj_class only where nothing allocates
check(CextRecord.scan('rb_path2class("A::B"); rb_const_get(rb_cObject, rb_intern_const("Racc"));')[2]["paths"] == %w[A::B Racc],
      "literal constant paths")
check(CextRecord.scan("rb_path2class(name); rb_const_get(k, id);")[2]["host_open"] ==
      ["rb_const_get of a computed name", "rb_path2class of a computed path"], "computed constant reads open the host")
host = ->(api, paths: [], open: [], computed: false, ctors: []) { CextRecord.host_facts(api, paths, open, computed, ctors) }
check(host.(%w[rb_ary_new rb_funcall rb_cObject rb_eArgError rb_path2class sqlite3_step]) == {"closed" => true},
      "closed host: builtin makers, a literal call, class objects, a library")
check(host.(%w[rb_ary_new rb_gv_get]) == {"closed" => false, "open" => ["rb_gv_get"]}, "an unlisted function opens the host")
check(host.(%w[rb_eval_string rb_catch]) == {"closed" => false, "open" => %w[rb_catch rb_eval_string]}, "listed open functions")
check(host.(%w[rb_obj_class rb_class2name]) == {"closed" => true}, "rb_obj_class without an allocation")
check(host.(%w[rb_obj_class rb_obj_alloc]) == {"closed" => false, "open" => ["rb_obj_class beside an allocation"]},
      "rb_obj_class beside an allocation")
check(host.(%w[rb_errinfo], paths: %w[A]) == {"closed" => true, "paths" => %w[A], "errinfo" => true}, "rb_errinfo's rule")
check(host.(%w[rb_funcall], computed: true) == {"closed" => false, "open" => ["a method ID the extension computed"]},
      "a computed ID opens the host")
check(CextRecord.scan("rb_funcall(obj, rb_sym2id(name), 0);")[2]["computed_ids"], "rb_sym2id marks computed IDs")
check(CextRecord.scan("rb_funcall(obj, sp_cext_scanned_sym2id(name), 0);")[2]["computed_ids"], "SYM2ID marks computed IDs")
['rb_intern(name);', 'rb_intern(kind(op));', 'rb_intern2(name, 2);', 'rb_intern2("abc", size);'].each do |call|
  ids, _, bridge = CextRecord.scan(call)
  check(ids.empty? && bridge["computed_ids"], "#{call} is a computed ID")
end
# (the names of interest alone: a parameter list gives its types' as well)
stub_ids = ->(c) { used, literal, open = CextRecord.stub_ids(c); [used, literal, (open & %w[a b c d id n o s]).sort] }
check(stub_ids.('static ID a, b = 0; void f(VALUE o, const ID c) { a = rb_intern("@a"); b = rb_intern(n); if (a == b) g(&d); ' \
                          'rb_ivar_get(o, a); rb_ivar_set(o, b, c); rb_ivar_get(o, rb_intern("@z")); rb_const_get(o, e[0]); }') ==
      [["a", "b", ""], ["a"], %w[b c d o]], "stub IDs are followed by variable")
{
  'rb_ivar_get(o, rb_intern2("@x", 2));' => [[], [], []],
  'rb_ivar_get(o, rb_intern("@" "x")); rb_ivar_get(o, (rb_intern("@y")));' => [[], [], []],
  'rb_ivar_get(o, rb_intern2("@xy", n)); rb_ivar_get(o, rb_intern(p));' => [[""], [], []],
  'a = rb_intern2("@x", 2); b = (rb_intern("@" "y")); c = rb_intern2("@x", n);' => [[], %w[a b], %w[c]],
  '((id) = rb_intern("@x")); rb_ivar_get(o, id);' => [%w[id], %w[id], []],
  'id = rb_intern("@x"); ((id) = rb_intern(sp(text))); rb_ivar_get(o, id);' => [%w[id], %w[id], %w[id]],
  '((s->id) = rb_intern(p)); if ((a) == b || (a) <= b) (a) = 0;' => [[], [], %w[id]],
  's.id = rb_intern("@x"); change(&s.id, p); rb_ivar_get(o, s.id); rb_ivar_get(o, q->id);' => [[""], %w[id], %w[s]],
  'id = rb_intern("@x"); change(&(id), p); rb_ivar_get(o, id);' => [%w[id], %w[id], %w[id]],
  's.id = rb_intern("@x"); s = make(p); rb_ivar_get(o, s.id);' => [[""], %w[id], %w[s]],
  'a = b = rb_intern("@x"); c = n ? rb_intern("@x") : d;' => [[], %w[b], %w[a c]],
  'id = rb_intern("@x"); id += n; a <<= 1; b++; --(c); if (d <= n || o >= n || s - n) {}' => [[], %w[id], %w[a b c id]],
  'id = rb_intern("@x"); VALUE g(VALUE o, ID (id)) { return rb_ivar_get(o, id); }' => [%w[id], %w[id], %w[id o]],
  'id = rb_intern("@x"); _Generic(0, int: id, default: d) = rb_intern(p); rb_ivar_get(o, id);' => [%w[id], %w[id], %w[d id]],
  'id = rb_intern("@x"); *(n ? &a : &b) = c; (*d) = 0; if (o && id) g(id + +1, id - -n, o && &s);' => [[], %w[id], %w[a b d n s]],
  'ID (id) = rb_intern("@x"); ID ((a)) = rb_intern(p); rb_ivar_get(o, id);' => [%w[id], %w[id], %w[a]],
  'ID id __attribute__((unused)) = rb_intern(p); ID a __asm__("a") __attribute__((unused)) = rb_intern("@x"); rb_ivar_get(o, id);' => [%w[id], %w[a], %w[id]],
  'id = rb_intern("@x"); if (id) { rb_ivar_get(o, id); } while (id) {} g(id);' => [%w[id], %w[id], []],
}.each { |c, ids| check(stub_ids.("void f(void) { #{c} }") == ids, "stub IDs of #{c}: #{stub_ids.(c)}") }
check(stub_ids.('static ID id; static char w[sizeof(id)]; void f(void) { id = rb_intern("@x"); rb_ivar_get(o, id); }') == [%w[id], %w[id], []],
      "a sizeof at file scope declares no parameter")
# a parameter holds what a caller gives, however it is spelled
[
  "ID id", "ID const id", "const volatile st_data_t id", "ID id __attribute__((unused))", "__attribute__((unused)) ID id",
  "ID (id)", "__typeof__(ID) id", "ID id, ...", "ID id[1]", "struct t { int x; } *t, ID id"
].map { |p| "static VALUE f(VALUE o, #{p}) {" }.push("static VALUE f(o, id) VALUE o; ID id; {").each do |f|
  ids = stub_ids.("#{f} return rb_ivar_get(o, id); } void g(void) { ID id = rb_intern(\"@x\"); }")
  check(ids == [%w[id], %w[id], %w[id o]], "stub IDs of #{f}: #{ids}")
end
check(!CextRecord.scan('rb_intern("a"); rb_intern2("abc", 2);')[2]["computed_ids"], "a literal ID is not a computed one")
check(CextRecord.scan("rb_funcallv(obj, id, argc, argv);")[2]["spread_sends"], "a computed rb_funcallv count marks spread sends")
check(CextRecord.scan("rb_apply(obj, rb_intern(\"call\"), params);")[2]["spread_sends"], "rb_apply marks spread sends")
check(!CextRecord.scan("rb_funcallv(obj, id, 2, argv);")[2]["spread_sends"], "a literal rb_funcallv count is no spread send")
# a name the C computes, as the method of a spread send (nokogiri's XPath
# handlers): the computed spread stub alone; as a Symbol's value, no send at all
computed_spread = CextRecord.scan("rb_funcallv(handler, rb_intern((const char *)name), argc, argv);")[2]
check(computed_spread["computed_spread"] && !computed_spread["computed_ids"], "a computed spread send's ID")
symbol_value = CextRecord.scan("rb_funcall(o, rb_intern(\"respond_to?\"), 1, (((VALUE)(rb_intern(name)) << 8) | 0x0c));")[2]
check(!symbol_value["computed_ids"] && !symbol_value["computed_spread"], "a computed ID as a Symbol value")
check(CextRecord.scan("rb_funcall(o, rb_intern(name), 0);")[2]["computed_ids"], "a computed rb_intern sent marks computed IDs")
{
  'rb_intern2("abc", 4)' => "exceeds",
  'rb_funcall(obj, id, argc)' => "arity",
  'rb_apply(obj, id)' => "argument count",
  'rb_block_call(obj, id, 1, argv)' => "argument count",
  'rb_iv_get(obj, name)' => "literal",
  'rb_iv_set(obj, "@@bad", value)' => "instance variable",
  'rb_eval_string_protect(code, &state)' => "literal",
  'rb_eval_string_protect("1")' => "literal",
  'rb_eval_string(code)' => "literal",
  'rb_to_id(value)' => "runtime-computed",
  'rb_check_id(&value)' => "runtime-computed",
}.each do |source, diagnostic|
  begin
    CextRecord.scan(source)
    raise "scanner unexpectedly accepted #{source}"
  rescue CextRecord::Refusal => e
    check(e.message.include?(diagnostic), "scanner wrong diagnostic: #{e.message}")
  end
end

Dir.mktmpdir("cext-recorder-test-") do |dir|
  manifest = File.join(dir, "manifest.json")
  ruby = File.join(dir, "declarations.rb")
  archive = File.join(dir, "extension.a")
  options = {name: "sample", init: "Init_sample", output: manifest, declarations: ruby, object_archive: archive,
             sources: [File.join(ROOT, "test/cext/recorder/definitions.c")]}
  m = CextRecord.record(**options)
  first = File.binread(manifest); first_ruby = File.binread(ruby)
  CextRecord.record(**options)
  check(first == File.binread(manifest), "manifest contains nondeterministic data")
  check(first_ruby == File.binread(ruby), "declarations contain nondeterministic data")
  check(CextRecord.command("ar", "t", archive).lines.map(&:strip).select { |n| n.end_with?(".o") } == ["extension0.o"], "retained extension object archive")
  first_archive = File.binread(archive)
  check(m["literal_ids"] == %w[sample strip], "macro/adjacent string ID scan")
  check(m["funcall_arities"] == [0], "funcall arity scan")
  defs = m["definitions"]
  check(defs.count { |d| d["kind"] == "method" } == 7, "method definitions")
  check(defs.select { |d| d.key?("function") }.map { |d| d["function"] } == (0..7).to_a, "function binding order")
  constants = defs.select { |d| d["kind"] == "constant" }.to_h { |d| [d["name"], d["value"]] }
  check(constants["ANSWER"] == {"type"=>"integer", "value"=>42}, "macro-defined constant")
  check(constants["SAME"]["value"] == true, "reopened module identity")
  check(constants["BYTES"]["hex"] == "7800ff", "binary/NUL string data")
  check(constants["BYTES"] == constants["SAME_BYTES"] && constants["BYTES"]["frozen"], "constant string identity/frozen state")
  syntax, status = Open3.capture2(RbConfig.ruby, "-c", ruby)
  check(status.success? && syntax.include?("Syntax OK"), "invalid declaration Ruby")

  refusals = {
    "allocation overflow during Init" => ["ruby_xmalloc2(SIZE_MAX, 2);", "allocation: integer overflow"],
    "zeroed allocation overflow during Init" => ["ruby_xcalloc(SIZE_MAX, 2);", "allocation: integer overflow"],
    "reallocation overflow during Init" => ["ruby_xrealloc2(NULL, SIZE_MAX, 2);", "allocation: integer overflow"],
    "object class during Init" => ['rb_obj_class(rb_cObject);', "rb_obj_class"],
    "class name during Init" => ['rb_class2name(rb_cObject);', "rb_class2name"],
    "float conversion during Init" => ['NUM2DBL(DBL2NUM(0.5));', "NUM2DBL"],
    "number conversion during Init" => ['NUM2LONG(INT2FIX(1));', "NUM2LONG"],
    "unknown constant type" => ['TYPE(rb_const_get(rb_cObject, rb_intern("External")));', "rb_type"],
    "hash read during Init" => ['rb_hash_aref(rb_cObject, Qnil);', "rb_hash_aref"],
    "Ruby execution" => ['rb_funcall(rb_cObject, rb_intern("name"), 0);', "rb_funcall"],
    "invalid constant lookup" => ['rb_const_get(rb_cObject, rb_intern("lower"));', "ASCII constant names"],
    "invalid class path" => ['rb_path2class("Shop::lower");', "ASCII constant names"],
    "path to a boolean" => ['rb_define_const(rb_cObject,"Enabled",Qtrue); rb_path2class("Enabled");', "rb_path2class"],
    "eval" => ['rb_eval_string("ENV[\\\"HOME\\\"]");', "rb_eval_string"],
    "runtime state" => ['rb_errinfo();', "rb_errinfo"],
    "environment" => ['getenv("HOME");', "getenv"],
    "clock" => ['time(0);', "time"],
    "file" => ['fopen("forbidden", "r");', "fopen"],
    "computed string ID" => ['extern ID rb_check_id(VALUE *); rb_check_id(0);', "runtime-computed"],
    "dynamic eval" => ['const char *code = "1"; rb_eval_string(code);', "literal"],
    "dynamic ivar" => ['const char *name = "@x"; rb_iv_get(rb_cObject, name);', "literal"],
    "computed ivar ID" => ['const char *name = "@x"; rb_ivar_get(rb_cObject, rb_intern(name));', "beside a computed rb_intern"],
    "computed ivar ID in a variable" => ['const char *name = "@x"; ID id = rb_intern("@y"); id = rb_intern(name); rb_ivar_set(rb_cObject, id, Qnil);', "beside a computed rb_intern"],
    "computed constant ID" => ['const char *name = "X"; rb_const_get(rb_cObject, rb_intern(name));', "beside a computed rb_intern"],
    "computed constant ID of a name used elsewhere" => ['ID name = rb_intern("Known"); } static VALUE look(VALUE o, const char *name) { return rb_const_get(o, rb_intern(name));', "beside a computed rb_intern"],
    "ivar read after write" => ['VALUE m=rb_define_module("M"); rb_iv_set(m, "@x", Qtrue); rb_iv_get(m, "@x");', "rb_iv_get"],
    "ivar on unresolved constant" => ['rb_iv_set(rb_const_get(rb_cObject, rb_intern("External")), "@x", Qnil);', "rb_iv_set"],
    "hidden ivar during Init" => ['rb_iv_set(rb_cObject, "-state", Qnil);', "rb_iv_set"],
    "Ruby ivar defined?" => ['rb_ivar_defined(rb_cObject, rb_intern("@x"));', "hidden instance variable"],
    "bad hidden ivar" => ['rb_iv_get(rb_cObject, "-");', "invalid literal instance variable"],
    "protected class query" => ['int state; rb_protect(rb_obj_class, rb_cObject, &state);', "rb_obj_class"],
    "catch during Init" => ['rb_catch("tag", 0, Qnil);', "rb_catch"],
    "vector call during Init" => ['rb_funcallv(rb_cObject, rb_intern("name"), 0, 0);', "rb_funcallv"],
    "API address" => ['ID (*intern)(const char *) = rb_intern; intern("strip");', "rb_intern"],
    "dynamic arity" => ['int argc = 0; rb_funcall(rb_cObject, rb_intern("name"), argc);', "rb_funcall"],
    "layout" => ['RBASIC(rb_cObject);', "object layout"],
    "pointer after export" => ['VALUE s=rb_str_new_cstr("x"); rb_define_const(rb_cObject,"S",s); RSTRING_PTR(s);', "RSTRING_PTR"],
    "export after pointer" => ['VALUE s=rb_str_new_cstr("x"); RSTRING_PTR(s); rb_define_const(rb_cObject,"S",s);', "exposed string"],
    "non-string length" => ['RSTRING_LEN(rb_cObject);', "expected string"],
    "late freeze" => ['VALUE m=rb_define_module("M"); VALUE s=rb_str_new_cstr("x"); rb_define_const(m,"S",s); rb_str_freeze(s);', "rb_str_freeze"],
    "wrong superclass" => ['rb_define_class("C",rb_cObject); rb_define_class("C",rb_cString);', "superclass mismatch"],
    "wrong kind" => ['rb_define_class("C",rb_cObject); rb_define_module("C");', "kind mismatch"],
    "unknown VALUE" => ['rb_define_const(rb_cObject,"X",(VALUE)0x1000);', "unknown recorder VALUE"],
    "constant alias definition" => ['VALUE c=rb_define_class("C",rb_cObject); rb_define_const(rb_cObject,"Alias",c); rb_define_class("Alias",rb_cObject);', "constant aliases"],
    "nonclass constant definition" => ['rb_define_const(rb_cObject,"C",Qtrue); rb_define_class("C",rb_cObject);', "expected a recorded class"],
    "bad constant name" => ['rb_define_const(rb_cObject,"lower",Qnil);', "ASCII constant names"],
    "hung Init" => ['for (;;) {}', "exceeded 10 seconds"],
    "unknown API" => ['extern void unavailable(void); unavailable();', "unavailable"]
  }
  # in C++ a reference may change any ID variable; an extension that makes no ivar or constant call from one records
  {
    'return ID2SYM(id);' => nil,
    'return rb_ivar_get(self, rb_intern("@x"));' => nil,
    'return rb_ivar_get(self, id);' => "beside a computed rb_intern",
  }.each do |body, refusal|
    cxx = File.join(dir, "ids.cpp")
    File.write(cxx, <<~CXX)
      #include <ruby.h>
      static void intern_id(ID &out, const char *name) { out = rb_intern(name); }
      static VALUE look(VALUE self, VALUE name) { ID id = rb_intern("@x"); intern_id(id, StringValueCStr(name)); #{body} }
      extern "C" void Init_ids(void) { rb_define_method(rb_define_class("Ids", rb_cObject), "look", RUBY_METHOD_FUNC(look), 1); }
    CXX
    said = begin
      CextRecord.record(name: "ids", init: "Init_ids", sources: [cxx], output: File.join(dir, "ids.json"))
      nil
    rescue CextRecord::Refusal => e
      e.message
    end
    check(refusal ? said&.include?(refusal) : said.nil?, "C++ #{body}: #{said.inspect}")
  end
  # what Init defines on a class from rb_struct_define would be lost: each way is refused by its function's name
  struct = 'VALUE s=rb_struct_define(NULL,"a",NULL); VALUE m=rb_define_module("M"); VALUE (*f)(ANYARGS)=(VALUE (*)(ANYARGS))Init_sample; '
  {
    "rb_define_method" => 'rb_define_method(s,"x",f,0);',
    "rb_define_private_method" => 'rb_define_private_method(s,"x",f,0);',
    "rb_define_singleton_method" => 'rb_define_singleton_method(s,"x",f,0);',
    "rb_define_module_function" => 'rb_define_module_function(s,"x",f,0);',
    "rb_define_alloc_func" => 'rb_define_alloc_func(s,(VALUE (*)(VALUE))Init_sample);',
    "rb_define_alias" => 'rb_define_alias(s,"x","to_s");',
    "rb_define_attr" => 'rb_define_attr(s,"x",1,0);',
    "rb_prepend_module" => 'rb_prepend_module(s,m);',
    "rb_include_module" => 'rb_include_module(s,m);',
    "rb_extend_object" => 'rb_extend_object(s,m);',
    "rb_undef_method" => 'rb_undef_method(s,"a");',
    "rb_undef_alloc_func" => 'rb_undef_alloc_func(s);',
    "rb_define_const" => 'rb_define_const(s,"X",Qnil);',
    "rb_define_class_under" => 'rb_define_class_under(s,"C",rb_cObject);',
    "rb_define_module_under" => 'rb_define_module_under(s,"C");',
    "rb_define_class" => 'rb_define_class("C",s);',
    "rb_class_new" => 'rb_class_new(s);',
  }.each do |api, body|
    api_named = %w[rb_define_class_under rb_define_module_under rb_define_class rb_class_new].include?(api) ? "rb_define_class/module" : api
    refusals["#{api} on a Struct"] = [struct + body, "#{api_named}: a class from rb_struct_define takes no"]
  end
  refusals.each do |label, (body, expected)|
    source = File.join(dir, "refused.c")
    File.write(source, "#include \"ruby.h\"\n#include <stdlib.h>\n#include <stdio.h>\n#include <time.h>\nvoid Init_sample(void) { #{body} }\n")
    begin
      CextRecord.record(**options.merge(sources: [source]))
      raise "#{label} unexpectedly accepted"
    rescue CextRecord::Refusal => e
      check(e.message.include?(expected), "#{label}: wrong diagnostic #{e.message}")
    end
    check(File.binread(manifest) == first && File.binread(ruby) == first_ruby && File.binread(archive) == first_archive, "#{label}: failed build replaced artifacts")
  end

  # Calls hidden in local macros and cross-TU helpers must be checked too.
  a = File.join(dir, "a.c"); b = File.join(dir, "b.c")
  File.write(a, '#include "ruby.h"' + "\nextern void helper(void); void Init_sample(void) { helper(); }\n")
  File.write(b, "#include <stdlib.h>\nvoid helper(void) { getenv(\"HOME\"); }\n")
  begin
    CextRecord.record(**options.merge(sources: [a,b]))
    raise "cross-TU environment access accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?("getenv"), "cross-TU diagnostic")
  end
  File.write(b, '#include "ruby.h"' + "\nvoid helper(void) { rb_define_module(\"Helper\"); }\n")
  check(CextRecord.record(**options.merge(sources: [a,b]))["definitions"].first["path"] == "Helper", "cross-TU definition")

  File.write(a, <<~C)
    #include <ruby.h>
    #include <netinet/in.h>
    void Init_sample(void) {
        if (in6addr_any.s6_addr[15] == 0 && in6addr_loopback.s6_addr[15] == 1)
            rb_define_module("IPv6");
    }
  C
  check(CextRecord.record(**options.merge(sources: [a]))["definitions"].first["path"] == "IPv6", "IPv6 address constants")

  # A frame larger than a page: Apple's clang probes it with __chkstk_darwin, which the compiler inserts as it does __stack_chk_fail (blurhash, bcrypt_pbkdf).
  File.write(a, '#include "ruby.h"' + "\nextern void helper(char *); void Init_sample(void) { char big[65536]; helper(big); }\n")
  File.write(b, '#include "ruby.h"' + "\nvoid helper(char *buf) { buf[0] = 0; rb_define_module(\"Helper\"); }\n")
  check(CextRecord.record(**options.merge(sources: [a,b]))["definitions"].first["path"] == "Helper", "a page-sized frame's stack probe")

  File.write(a, <<~C)
    #include <ruby.h>
    #include <string.h>
    extern int (bcmp)(const void *, const void *, size_t);
    extern void (bzero)(void *, size_t);
    extern char *(stpcpy)(char *, const char *);
    void Init_sample(void) {
        char buf[16];
        bzero(buf, sizeof(buf));
        char *end = stpcpy(buf, "copy");
        if (end == buf + 4 && !bcmp(buf, "copy", 5)) rb_define_module("Copied");
    }
  C
  [[], ["-O2"]].each do |flags|
    recorded = CextRecord.record(**options.merge(sources: [a], cflags: flags))
    check(recorded["definitions"].first["path"] == "Copied", "libc memory helpers #{flags.inspect}")
  end

  # An assembly source is built and linked, not scanned; one that calls Ruby's C API is refused.
  asm = File.join(dir, "machine.S")
  prologue = "#if defined(__APPLE__)\n#define SYMBOL(name) _##name\n#else\n#define SYMBOL(name) name\n#endif\n"
  File.write(a, '#include "ruby.h"' + "\nextern int machine_word; void Init_sample(void) { if (machine_word == 7) rb_define_module(\"Machine\"); }\n")
  File.write(asm, prologue + "\t.data\n\t.globl SYMBOL(machine_word)\nSYMBOL(machine_word):\n\t.long 7\n")
  check(CextRecord.record(**options.merge(sources: [a,asm]))["definitions"].first["path"] == "Machine", "an assembly source's data")
  File.write(asm, prologue + "\t.data\n\t.globl SYMBOL(machine_word)\nSYMBOL(machine_word):\n\t.long 7\n\t.quad SYMBOL(rb_str_new)\n")
  begin
    CextRecord.record(**options.merge(sources: [a,asm]))
    raise "assembly calling Ruby's C API accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?("rb_str_new") && e.message.include?("assembly"), "assembly calling Ruby's C API")
  end

  File.write(a, <<~C)
    #include <ruby.h>
    extern void optional_hook(void) __attribute__((weak));
    void Init_sample(void) {
        if (optional_hook) optional_hook();
        rb_define_module("NoHook");
    }
  C
  recorded = CextRecord.record(**options.merge(sources: [a], libs: []))
  check(recorded["definitions"].first["path"] == "NoHook", "an absent weak hook")

  if RUBY_PLATFORM.include?("darwin")
    check(recorded["link_flags"] == ["-Wl,-U,_optional_hook"], "a missing weak hook needs a Darwin linker flag")
  end
  File.write(b, "extern void optional_hook(void); void call_hook(void) { optional_hook(); }\n")
  begin
    CextRecord.record(**options.merge(sources: [a, b], libs: []))
    raise "a strong reference to the missing hook was accepted"
  rescue CextRecord::Refusal => e
    check(e.message.include?("optional_hook"), "missing required hook diagnostic")
  end

  # A macro-produced literal survives preprocessing; comments do not create IDs.
  text = "# 1 \"fixture.c\"\nrb_intern(\"str\" \"ip\"); rb_funcall(v, id, 1, (a,b));"
  check(CextRecord.scan(text).first(2) == [["strip"], [1]], "nested argument tokenization")
  puts "cext-recorder-test: pass"
end
