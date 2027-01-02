require 'fileutils'
require 'tmpdir'
require 'open3'
require 'rbconfig'
require 'shellwords'
require_relative '../../tools/cext-record'
ROOT = File.expand_path('../..', __dir__)
# backtrace(3) is libexecinfo's on the BSDs
PLATFORM_LIBS = RbConfig::CONFIG['host_os'].match?(/freebsd|netbsd|openbsd/) ? ['-lexecinfo'] : []
def command(*args, env: {}, chdir: ROOT)
  out, err, status = Open3.capture3(env, *args, chdir: chdir)
  raise "#{args.join(' ')}\n#{out}#{err}" unless status.success?
  out
end
Dir.mktmpdir('spinel-cext-compiler-') do |tmp|
  CextRecord.record(name: 'sample', init: 'Init_sample',
    sources: [File.join(ROOT, 'test/cext/compiler/sample.c')],
    output: File.join(tmp, 'sample.json'), declarations: File.join(tmp, 'sample.rb'),
    object_archive: File.join(tmp, 'sample.a'))
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/program.rb'), File.join(tmp, 'program.rb'))
  exe = File.join(tmp, 'program')
  command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--link', File.join(tmp, 'sample.a'), '-o', exe)
  c_file = File.join(tmp, 'program.c')
  command(File.join(ROOT, 'bin/spinel'), '-c', '--no-line-map', File.join(tmp, 'program.rb'), '-o', c_file)
  c_text = File.read(c_file)
  raise 'an unrelated Array lost its typed representation' unless c_text.match?(/sp_IntArray\s*\*\s*(?:const\s+)?lv_untouched/)
  raise 'a fresh map widened its unrelated source' unless c_text.match?(/sp_IntArray\s*\*\s*(?:const\s+)?lv_source/ )
  build_recipe = command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--print-build', '--link', File.join(tmp, 'sample.a'), '-o', exe)
  raise 'print-build omitted the extension headers' unless build_recipe.lines.any? { |line| line.start_with?('include ') && File.expand_path(line.delete_prefix('include ').strip) == File.join(ROOT, 'include') }
  refusal_source = File.join(tmp, 'runtime-refusal.rb')
  File.write(refusal_source, "class CextRubyOwner; class Failure < StandardError; end; end; require_relative 'sample'; CextBox.new; Thread.new { 1 }.join\n")
  scratch = File.join(tmp, 'driver-tmp'); FileUtils.mkdir_p(scratch)
  sdk = File.join(tmp, 'wasi-sdk'); FileUtils.mkdir_p(File.join(sdk, 'bin'))
  File.write(File.join(sdk, 'bin', 'clang'), '')
  out, err, status = Open3.capture3({'TMPDIR' => scratch, 'WASI_SDK' => sdk}, File.join(ROOT, 'bin/spinel'), refusal_source, '--target=wasm32-wasi', '-o', exe + '-refused')
  raise "missing runtime refusal: #{out}#{err}" if status.success? || !err.include?('native exception runtime')
  raise 'runtime refusal leaked generated C' unless Dir[File.join(scratch, 'spinel_out_*')].empty?
  missing_reference = File.join(tmp, 'missing-reference.rb')
  File.write(missing_reference, "require_relative 'sample'; CextBox.new\n")
  out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), '-c', missing_reference, '-o', File.join(tmp, 'missing-reference.c'))
  raise "missing external class reference accepted: #{out}#{err}" if status.success? || !err.include?('C extension class was not registered')
  # A fresh Array a builtin call makes, handed to C, is held in a slot pinned
  # to the general Array; the typed Array assigned to it must not read as a
  # change of that slot every round
  producer = File.join(tmp, 'producer.rb')
  File.write(producer, "class CextRubyOwner; class Failure < StandardError; end; end\nrequire_relative 'sample'\n" \
                       "def nums(s)\n  w = [s.to_i, 2]\n  w + Array.new(2, 0)\nend\n" \
                       "box = CextBox.new\nbox.store(nums('1'))\np box.get\n")
  out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), producer, '--link', File.join(tmp, 'sample.a'), '-o', exe + '-producer')
  raise "array producer: #{out}#{err}" unless status.success?
  raise "array producer: the fixpoint ran to its cap\n#{err}" if err.include?('did not converge')
  raise 'array producer: wrong value' unless command(exe + '-producer') == "[1, 2, 0, 0]\n"
  actual = command(exe)
  ['SPINEL_GC_STRESS', 'SPINEL_GC_MINOR', 'SPINEL_GC_SLAB'].each do |mode|
    value = mode == 'SPINEL_GC_SLAB' ? '0' : '1'
    stressed = command(exe, env: {mode => value, 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "#{mode} changed the output" unless stressed == actual
  end
  {
    '__cext_extension("bad", "Init_bad", 2)' => 'manifest version',
    '__cext_extension("bad", "Init_bad", 1); __cext_class("Bad", "Object"); __cext_method("Bad", "m", "instance", "public", 16, 0)' => 'arity',
    '__cext_extension("bad", "Init_bad", 1); __cext_allocator("Missing", 0)' => 'manifest class',
    '__cext_extension("bad", "Init_bad", 1); __cext_unknown(0)' => 'unknown C extension declaration',
    '__cext_extension("bad", "Init_bad", 1); __cext_class("Bad", "Object"); __cext_method("Bad", "m", "singleton", "private", 0, 0)' => 'private C extension singleton',
    '__cext_extension("bad", "Init_bad", 1); __cext_class("Bad", "Object"); __cext_constant("Bad", "Foo::BAR", "nil", nil, nil, nil)' => 'constant key must be a single name'
  }.each_with_index do |(source, reason), i|
    file = File.join(tmp, "refusal#{i}.rb")
    File.write(file, source)
    out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), '-c', file, '-o', File.join(tmp, "refusal#{i}.c"))
    raise "missing refusal #{reason}: #{out}#{err}" if status.success? || !err.include?(reason)
  end
  cc = Shellwords.split(ENV.fetch('CC', RbConfig::CONFIG['CC']))
  checked_bridge = File.join(tmp, 'checked-bridge.o')
  command(*cc, '-O2', '-DSP_CEXT', '-Dcalloc=counted_calloc', "-I#{ROOT}/lib", "-I#{ROOT}/include", '-c', File.join(ROOT, 'lib/sp_cext_bridge.c'), '-o', checked_bridge)
  bridge_source = File.join(tmp, 'bridge-check.c')
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/bridge-check.c'), bridge_source)
  bridge_exe = File.join(tmp, 'bridge-check')
  command(*cc, '-O2', "-I#{ROOT}/lib", "-I#{ROOT}/include", bridge_source, checked_bridge, File.join(tmp, 'sample.a'), File.join(ROOT, 'lib/libspinel_cext_rt.a'), *PLATFORM_LIBS, '-lm', '-o', bridge_exe)
  command(bridge_exe)
  command(bridge_exe, env: {'SPINEL_GC_STRESS' => '1'})
  native = File.join(tmp, 'cruby')
  FileUtils.mkdir_p(native)
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/sample.c'), File.join(native, 'sample.c'))
  FileUtils.cp(File.join(ROOT, 'test/cext/compiler/program.rb'), File.join(native, 'program.rb'))
  command(RbConfig.ruby, '-rmkmf', '-e', 'create_makefile("sample")', chdir: native)
  command('make', "CC=#{ENV.fetch('CC', RbConfig::CONFIG['CC'])}", env: CextRecord::MAKE_ENV, chdir: native)
  expected = command(RbConfig.ruby, '-EUTF-8', File.join(native, 'program.rb'))
  raise "CRuby differs\nexpected:\n#{expected}\nactual:\n#{actual}" unless actual == expected
  declarations = File.join(tmp, 'sample.rb')
  original = File.read(declarations)
  File.write(File.join(tmp, 'names.rb'), "module CextRubyOwner; class Failure < StandardError; end; end; require_relative 'sample'\n")
  %w[store SYM].each do |name|
    File.write(declarations, original.sub(name.dump, "Recorded".dump))
    command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'names.rb'), '--link', File.join(tmp, 'sample.a'), '-o', exe)
    _out, err, status = Open3.capture3(exe)
    raise "accepted a different registration for #{name}: #{err}" unless status.exitstatus == 1 && err.include?("#{name} where the recorder saw Recorded")
  end
end
# An extension and its program, compiled plain, with shared Strings and under GC
# stress, each printing what CRuby prints with the same C built by mkmf.
def cruby_oracle(name, assembly: [], cc: nil, program: name, libs: nil)
  Dir.mktmpdir("spinel-cext-#{name}-") do |tmp|
    source = File.join(ROOT, "test/cext/compiler/#{name}.c")
    recorded = File.join(ROOT, "test/cext/compiler/#{program}.rb.expected")
    program = File.join(ROOT, "test/cext/compiler/#{program}.rb")
    archive = File.join(tmp, "#{name}.a")
    machine = assembly.map { |file| File.join(ROOT, "test/cext/compiler", file) }
    CextRecord.record(name: name, init: "Init_#{name}", sources: [source, *machine], libs: libs,
      output: File.join(tmp, "#{name}.json"), declarations: File.join(tmp, "#{name}.rb"),
      object_archive: archive)
    FileUtils.cp(program, File.join(tmp, 'program.rb'))
    exe = File.join(tmp, 'program')
    command(File.join(ROOT, 'bin/spinel'), File.join(tmp, 'program.rb'), '--link', archive, *("--cc=#{cc}" if cc), '-o', exe)
    actual = command(exe)
    stressed = command(exe, env: {'SPINEL_GC_STRESS' => '1', 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "GC stress changed the #{name} output" unless stressed == actual
    native = File.join(tmp, 'cruby')
    FileUtils.mkdir_p(native)
    FileUtils.cp(source, File.join(native, "#{name}.c"))
    machine.each { |file| FileUtils.cp(file, native) }
    FileUtils.cp(program, File.join(native, 'program.rb'))
    # Not mkmf's own source list: it takes no .S, so the objects are named as bcrypt's extconf names them.
    objects = ["#{name}.o", *assembly.map { |file| File.basename(file, '.*') + '.o' }]
    command(RbConfig.ruby, '-rmkmf', '-e', "$objs = #{objects.inspect}; create_makefile(#{name.dump})", chdir: native)
    command('make', "CC=#{ENV.fetch('CC', RbConfig::CONFIG['CC'])}", env: CextRecord::MAKE_ENV, chdir: native)
    # (the locale decides the encoding of rb_locale_str_new)
    expected = command(RbConfig.ruby, '-EUTF-8', File.join(native, 'program.rb'), env: {'LC_ALL' => 'C.UTF-8'})
    raise "stale #{name} CRuby expectation" if File.file?(recorded) && File.read(recorded) != expected
    raise "CRuby differs on #{name}\nexpected:\n#{expected}\nactual:\n#{actual}" unless actual == expected
    yield tmp, archive if block_given?
  end
end
cruby_oracle('arywrite')
cruby_oracle('dataslot')
cruby_oracle('display')
cruby_oracle('errclasses')
cruby_oracle('extstr')
cruby_oracle('hashupdate')
cruby_oracle('lenint')
cruby_oracle('initbuf')
cruby_oracle('proccall')
cruby_oracle('cstreams')
cruby_oracle('ioprint')
cruby_oracle('dispatch')
cruby_oracle('numnew')
cruby_oracle('objmethod')
cruby_oracle('object_class')
cruby_oracle('modname')
cruby_oracle('ancestry')
cruby_oracle('cbuiltins')
cruby_oracle('initvm')
cruby_oracle('defclass')
cruby_oracle('boundp')
cruby_oracle('numbers')
cruby_oracle('decimal')
cruby_oracle('initfloat')
cruby_oracle('integer_receivers')
cruby_oracle('longlong')
cruby_oracle('string_cat')
cruby_oracle('timenum')
cruby_oracle('toary')
cruby_oracle('types')
cruby_oracle('datatypes')
cruby_oracle('untyped')
cruby_oracle('modinit')
cruby_oracle('memerror')
cruby_oracle('memops')
cruby_oracle('tmpbuf')
cruby_oracle('modtype')
cruby_oracle('extractkw')
cruby_oracle('fdnonblock')
cruby_oracle('arrays')
cruby_oracle('arycopy')
cruby_oracle('aryread')
cruby_oracle('aryremove')
cruby_oracle('aryview')
cruby_oracle('fdmax')
cruby_oracle('catch_throw')
cruby_oracle('ensure_exits')
cruby_oracle('blockdata')
cruby_oracle('frozencheck')
cruby_oracle('rescues')
cruby_oracle('held_values')
cruby_oracle('endproc')
cruby_oracle('makebt') do |tmp, archive|
  exe = File.join(tmp, 'debug')
  command(File.join(ROOT, 'bin/spinel'), '--debug', File.join(tmp, 'program.rb'), '--link', archive, '-o', exe)
  raise 'unexpected C extension backtrace' unless command(exe) == command(File.join(tmp, 'program'))
end
cruby_oracle('typed_errors')
cruby_oracle('sealed')
cruby_oracle('bulk')
cruby_oracle('timenew')
cruby_oracle('struct_values')
cruby_oracle('aryplus')
cruby_oracle('structnil')
cruby_oracle('rangeget')
cruby_oracle('made')
cruby_oracle('abstract_base')
cruby_oracle('allocclass')
cruby_oracle('arysort')
cruby_oracle('const_defined')
cruby_oracle('constwords')
cruby_oracle('class_lookup')
cruby_oracle('objcopy')
cruby_oracle('objcopy', program: 'objcopy_threads')
cruby_oracle('symbol_ids')
cruby_oracle('topsend')
cruby_oracle('kernelref')
cruby_oracle('idname')
cruby_oracle('idkind')
cruby_oracle('opids')
# A to_int changed in a form the compiler does not follow is refused where a conversion runs
cruby_oracle('intconv') do |tmp, archive|
  file = File.join(tmp, 'refused.rb')
  File.write(file, "require_relative 'intconv'\nclass Rational; def forty = 40; alias to_int forty; end\n" \
                   "begin; IntConv.convert(7r/2); rescue NotImplementedError => e; puts e.message; end\n" \
                   "begin; IntConv.check(7r/2); rescue NotImplementedError => e; puts e.message; end\n")
  command(File.join(ROOT, 'bin/spinel'), file, '--link', archive, '-o', File.join(tmp, 'refused'))
  want = "converting a Rational is supported only where the program's to_int is a def in the class's body\n" * 2
  raise "rb_to_int by an alias: #{want}" unless command(File.join(tmp, 'refused')) == want
end
cruby_oracle('intconv', program: 'intconv_undef')
cruby_oracle('encoding_indexes')
cruby_oracle('rbint')
cruby_oracle('convenc')
cruby_oracle('localeout')
cruby_oracle('strexport')
cruby_oracle('symbol_names')
cruby_oracle('strtimes')
cruby_oracle('encdefault')
cruby_oracle('nameerror')
cruby_oracle('feed')
cruby_oracle('arysize')
cruby_oracle('iopath')
cruby_oracle('filenames')
cruby_oracle('kept_arrays')
cruby_oracle('keptpins')
cruby_oracle('aryends')
cruby_oracle('aryeach')
cruby_oracle('initcopy')
cruby_oracle('block_self')
cruby_oracle('argcheck')
cruby_oracle('getkw')
cruby_oracle('calleach')
cruby_oracle('warnio')
cruby_oracle('waitfd')
cruby_oracle('unimpl')
cruby_oracle('yieldhash')
cruby_oracle('formats')
cruby_oracle('strformat')
cruby_oracle('strformat_args')
cruby_oracle('yields')
cruby_oracle('categories') do |tmp, _|
  _, warnings, status = Open3.capture3(File.join(tmp, 'program'))
  expected = "warning: new 1\nwarning: old 2\nwarning: slow 2\n"
  raise "unexpected category warnings: #{warnings}" unless status.success? && warnings == expected
end
cruby_oracle('widths')
cruby_oracle('hidden_ivars')
cruby_oracle('errraise')
cruby_oracle('attrget')
cruby_oracle('initivar')
cruby_oracle('cloexec', libs: [])
cruby_oracle('raise_program_class')
cruby_oracle('initpath')
cruby_oracle('encraise')
cruby_oracle('sysstr', libs: [])
cruby_oracle('conversions')
cruby_oracle('string_concat')
cruby_oracle('arycheck')
# A builtin class is keyed by its name's characters, so a program built by the other compiler family than the runtime keeps CLASS_OF(v) == rb_cString
def compiler_family(cc)
  `#{cc} --version 2>&1`.include?('clang') ? :clang : :gcc
end
runtime_cc = ENV.fetch('CC', 'cc')
other_cc = %w[gcc clang].find { |cc| system("command -v #{cc} >/dev/null 2>&1") && compiler_family(cc) != compiler_family(runtime_cc) }
cruby_oracle('conversions', cc: other_cc) if other_cc
cruby_oracle('spread_sends')
cruby_oracle('applyargs')
cruby_oracle('callbacks')
cruby_oracle('sends')
cruby_oracle('checkcall')
cruby_oracle('callback_versions')
cruby_oracle('syserr')
cruby_oracle('streamcheck')
cruby_oracle('string_returns')
cruby_oracle('excstr')
cruby_oracle('initguard')
cruby_oracle('nestedid')
cruby_oracle('strdbl')
cruby_oracle('yield_next_result')
cruby_oracle('procnew')
cruby_oracle('framename')
cruby_oracle('string_buffers')
cruby_oracle('strcopy')
cruby_oracle('locktmp')
cruby_oracle('inittype')
cruby_oracle('uint')
cruby_oracle('asciitest')
cruby_oracle('coderange')
cruby_oracle('charspan')
cruby_oracle('string_copies')
cruby_oracle('strlength')
cruby_oracle('internstr')
cruby_oracle('object_queries')
cruby_oracle('strcmp')
cruby_oracle('obj_as_string')
cruby_oracle('strcoerce')
cruby_oracle('socket_class') do |tmp, _archive|
  source = File.join(tmp, 'unloaded.rb')
  File.write(source, "require_relative 'socket_class'\n")
  _out, err, status = Open3.capture3(File.join(ROOT, 'bin/spinel'), '-c', source, '-o', File.join(tmp, 'unloaded.c'))
  raise "accepted Socket before require: #{err}" if status.success? || !err.include?('C extension class was not registered')
end
cruby_oracle('objhash')
cruby_oracle('text_scan')
cruby_oracle('strdump')
cruby_oracle('scrub')
cruby_oracle('objenc')
cruby_oracle('musttype')
cruby_oracle('asciistr')
cruby_oracle('private_sends')
cruby_oracle('given_allocator')
cruby_oracle('cprotected')
cruby_oracle('st_hashes')
cruby_oracle('ifnone')
cruby_oracle('hashwrite')
cruby_oracle('numtable')
cruby_oracle('hash_queries')
cruby_oracle('hashdel')
cruby_oracle('collection')
cruby_oracle('hashstep')
cruby_oracle('unsigned_longs')
cruby_oracle('ptrnum')
cruby_oracle('systypes')
cruby_oracle('assembly_sources', assembly: ['assembly_answer.S'])
cruby_oracle('util_strdup')
cruby_oracle('bigconv')
cruby_oracle('bigsmall')
cruby_oracle('digits')
cruby_oracle('timespec')
cruby_oracle('dblconv')
cruby_oracle('integer_queries')
cruby_oracle('numparts')
cruby_oracle('packing')
cruby_oracle('unpackint')
cruby_oracle('integer_conversions')
cruby_oracle('inum')
# A to_int of the program's own; one changed in a form the compiler does not follow is refused where a conversion runs
cruby_oracle('integer_conversions', program: 'numeric_to_int') do |tmp, archive|
  ['def forty = 40; alias to_int forty', 'def to_i = 40', 'prepend(Module.new { def to_int = 40 })'].each do |body|
    file = File.join(tmp, 'refused.rb')
    File.write(file, "require_relative 'integer_conversions'\nclass Rational; #{body}; end\np IntConv.long(Complex(3, 0))\n" \
                     "begin; IntConv.long(7r/2); rescue NotImplementedError => e; puts e.message; end\n")
    command(File.join(ROOT, 'bin/spinel'), file, '--link', archive, '-o', File.join(tmp, 'refused'))
    want = "3\nconverting a Rational is supported only where the program's to_int is a def in the class's body\n"
    raise "to_int by #{body}: #{want}" unless command(File.join(tmp, 'refused')) == want
  end
end
# A subclass of Numeric, or an undef of to_int, beside them
cruby_oracle('integer_conversions', program: 'numeric_subclass_to_int')
cruby_oracle('integer_conversions', program: 'numeric_undef_to_int')
cruby_oracle('string_constants')
cruby_oracle('safeval')
cruby_oracle('strappend')
cruby_oracle('catf')
cruby_oracle('rangec')
cruby_oracle('constid')
cruby_oracle('globaldef')
cruby_oracle('opened_consts')
cruby_oracle('cprepend')
cruby_oracle('kernelsends')
puts 'C extension compiler bridge: CRuby oracle and GC modes passed'
