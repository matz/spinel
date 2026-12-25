# no_block_gen.rb -- write the builtin methods of CRuby that do not read the
# block of a call (src/no_block.h, for fx_block_ignored in src/builtin.c).
#
# Usage: ruby tools/no_block_gen.rb RUBY_SOURCE_DIR > src/no_block.h
#
# Two sources have to agree on a method: its signatures in the rbs gem, and
# the source of CRuby. There a method written in C counts as one that reads a
# block when its function, or a function which that one calls, uses one of
# READERS, and a method written in Ruby when its body has a yield or names a
# block. A method that one source alone knows is left out, as is one on which
# the two differ: Fluxpinel stops at a block that it does not know to be
# ignored.

require "rbs"

READERS = %w[rb_block_given_p rb_need_block rb_yield rb_yield_values rb_yield_values2 rb_yield_splat rb_yield_block
             rb_yield_force_blockarg rb_yield_lambda rb_yield_refine_block rb_yield_assoc_or_values rb_block_proc
             rb_block_lambda rb_block_call rb_block_call_kw rb_block_pair_yield rb_block_arity RETURN_ENUMERATOR
             RETURN_SIZED_ENUMERATOR RETURN_SIZED_ENUMERATOR_KW RETURN_ENUMERATOR_KW rb_vm_frame_block_handler
             rb_passed_block rb_funcall_passing_block rb_funcall_passing_block_kw rb_funcall_with_block
             rb_funcall_with_block_kw rb_iterate VM_CF_BLOCK_HANDLER rb_vm_make_proc check_block_handler
             vm_passed_block_handler rb_call_super rb_call_super_kw rb_eval_cmd_kw rb_obj_call_init
             rb_obj_call_init_kw rb_class_new_instance_pass_kw rb_mod_module_exec rb_obj_instance_exec].to_h { [_1, true] }
# the evaluator and the rest of the interpreter: every call reaches a yield
# through it, so a function there counts by its own body alone
CORE = /\A(vm|eval|gc|error|iseq|compile|proc|load|cont|signal|debug|jit|thread_|parse|node|symbol|ractor|shape|imemo|variable|method|transcode|encoding|weakmap)/
ERRORS = /\Arb_scan_args|\Arb_raise|\Arb_exc_|_error\z|\Adomain_error|\Arb_warn|\Arb_inspect\z|\Arb_funcall/
KEYWORDS = %w[if while for switch return sizeof do else case defined typeof].freeze
SKIP = /\A(Gem|RubyVM|InstructionSequence|Ractor|TracePoint|RbConfig|Ruby::Box|IO::Buffer|Fiber::Scheduler|FileTest|GC::Profiler|OpenSSL|Etc|Coverage|ErrorHighlight|Process::Tms)/

# these answer from the frame of the call, which Fluxpinel gives a call with no block alone
FRAME = %w[__callee__ __dir__ __method__ binding block_given? caller caller_locations global_variables local_variables nesting].freeze

dir = ARGV.fetch(0)
sources = Dir["#{dir}/*.c", "#{dir}/ext/*/*.c"].sort.to_h do |f|
  [File.basename(f), File.binread(f).gsub(%r{/\*.*?\*/}mn, "").gsub(%r{//[^\n]*}n, "")]
end

words = Hash.new { |h, k| h[k] = [] }
file = {}
sources.each do |base, text|
  name = body = nil
  text.each_line do |line|
    if body.nil? && (m = line.match(/\A(?:[A-Za-z_][\w \t*]*?[ \t*])?(\w+)[ \t]*\(/)) && !KEYWORDS.include?(m[1]) && !line.match?(/;\s*\z/)
      name = m[1]
    end
    body = +"" if name && line.start_with?("{")
    body << line if body
    next unless body && line.start_with?("}")
    ids = body.scan(/\b[A-Za-z_]\w*\b/).uniq
    ids << "rb_block_proc" if body.match?(/rb_scan_args\w*\s*\([^;]*"[^"]*&"/)
    words[name].concat(ids)
    file[name] ||= base
    name = body = nil
  end
  text.scan(/^#\s*define\s+(\w+)[ \t]+(\w+)\s*$/) { |a, b| words[a] << b; file[a] ||= base }
  text.scan(/^#\s*define\s+(\w+)\([^)]*\)((?:.*\\\n)*.*)$/) { |a, b| words[a].concat(b.scan(/\b[A-Za-z_]\w*\b/).uniq); file[a] ||= base }
end

known = {}
reads = lambda do |fn, seen, top|
  return true if known[fn]
  return false if seen[fn] || !words.key?(fn)
  seen[fn] = true
  return known[fn] = true if words[fn].any? { READERS[_1] }
  return false if fn.match?(ERRORS) || (!top && file[fn].match?(CORE))
  words[fn].any? { |w| words.key?(w) && reads.(w, seen, false) } && (known[fn] = true)
end

const = { "rb_mKernel" => "Kernel", "rb_cObject" => "Object", "rb_cBasicObject" => "BasicObject", "rb_cModule" => "Module",
          "rb_cClass" => "Class", "rb_cNilClass" => "NilClass", "rb_cTrueClass" => "TrueClass", "rb_cFalseClass" => "FalseClass" }
sources.each_value do |text|
  text.scan(/(\w+)\s*=\s*rb_(?:struct_)?define_(?:class|module|class_under|module_under|without_accessor|without_accessor_under|class_id_under)\s*\(([^;]*?)"([\w:]+)"/) do |var, before, name|
    outer = const[before[/(\w+)\s*,\s*\z/, 1]]
    const[var] ||= outer && outer != "Object" ? "#{outer}::#{name}" : name
  end
end

# [class, method, 1 for a method of the class itself] => whether it reads a block, nil when that is not known
source = {}
note = ->(key, value) { source[key] = source[key] || value if value || !source.key?(key) }
sources.each_value do |text|
  text.scan(/rb_define_(\w*(?:method|function)\w*)\s*\(\s*(?:rb_singleton_class\((\w+)\)|(\w+))\s*,\s*"([^"]+)"\s*,\s*(?:RUBY_METHOD_FUNC\()?(\w+)/) do |kind, meta, var, name, fn|
    cls = const[meta || var] or next
    value = !words.key?(fn) || reads.(fn, {}, true)
    note.([cls, name, meta || kind.match?(/singleton|module_function/) ? 1 : 0], value)
    note.([cls, name, 0], value) if kind.include?("module_function")
  end
  text.scan(/\bdefine_filetest_function\s*\(\s*"([^"]+)"\s*,\s*(\w+)/) { |name, fn| note.(["File", name, 1], !words.key?(fn) || reads.(fn, {}, true)) }
  text.scan(/rb_define_global_function\s*\(\s*"([^"]+)"\s*,\s*(\w+)/) do |name, fn|
    value = !words.key?(fn) || reads.(fn, {}, true)
    [0, 1].each { note.(["Kernel", name, _1], value) }
  end
end
sources.each_value do |text|
  text.scan(/rb_define_alias\s*\(\s*(?:rb_singleton_class\((\w+)\)|(\w+))\s*,\s*"([^"]+)"\s*,\s*"([^"]+)"/) do |meta, var, name, old|
    cls = const[meta || var] or next
    side = meta ? 1 : 0
    note.([cls, name, side], source[[cls, old, side]]) if source.key?([cls, old, side])
  end
end
Dir["#{dir}/*.rb"].sort.each do |f|
  cls = outer = nil
  meta = false
  File.read(f, encoding: "UTF-8").split(/^(?=\s*(?:class|module|def)\b)/).each do |part|
    if (m = part.match(/\A([ \t]*)(?:class|module)\s+(<<\s*self|[\w:]+)/))
      if m[2].start_with?("<<")
        meta = true
      else
        outer = m[2] if m[1].empty?
        cls = m[1].empty? ? m[2] : "#{outer}::#{m[2]}"
        meta = false
      end
    elsif cls && (m = part.match(/\A\s*def\s+(self\.)?([^\s(;=]+=?|==|===|\[\]=?)/))
      note.([cls, m[2], m[1] || meta ? 1 : 0], part.gsub(/^\s*#.*$/, "").match?(/yield|block|&\w/))
    end
  end
end

env = RBS::Environment.from_loader(RBS::EnvironmentLoader.new).resolve_type_names
builder = RBS::DefinitionBuilder.new(env: env)
rows = Hash.new { |h, k| h[k] = [] }
env.class_decls.each_key do |type|
  name = type.to_s.delete_prefix("::")
  next if name.match?(SKIP)
  cls = begin
    Object.const_get(name)
  rescue NameError
    next
  end
  [0, 1].each do |side|
    defs = begin
      side.zero? ? builder.build_instance(type) : builder.build_singleton(type)
    rescue RBS::BaseError
      next
    end
    defs.methods.each do |method, d|
      own = begin
        side.zero? ? cls.instance_method(method).owner == cls : cls.method(method).owner == cls.singleton_class
      rescue NameError
        false
      end
      rows[[name, side]] << method.to_s if own && !FRAME.include?(method.to_s) && source[[name, method.to_s, side]] == false && d.defs.none? { _1.type.block }
    end
  end
end

puts "/* Written by tools/no_block_gen.rb from CRuby #{RUBY_VERSION}: the builtin methods that do not read a block, by the"
puts "   class or module that has them; side is 1 for the methods of the class itself. */"
puts "static const struct { const char *cls; int side; const char *names; } fx_no_block[] = {"
rows.reject { |_, names| names.empty? }.sort.each do |(name, side), names|
  puts "  { #{name.dump}, #{side},"
  line = +"   "
  names.uniq.sort.each do |n|
    line, _ = +"   ", puts(line) if line.size + n.size > 108
    line << " \" #{n.gsub("\\") { "\\\\" }} \""
  end
  puts line, "  },"
end
puts "};"
