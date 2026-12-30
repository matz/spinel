require 'tmpdir'
require 'fileutils'
require_relative '../../tools/cext-build'
require 'rbconfig'
Dir.mktmpdir('spinel-cext-mixed-') do |root|
  File.write(File.join(root, 'spin.toml'), <<~TOML)
    [cext.mixed]
    init = "Init_mixed"
    sources = ["mixed.c", "helper.cpp"]
    cflags = ["-std=c11"]
    require = "mixed"
  TOML
  File.write(File.join(root, 'mixed.c'), <<~C)
    #include <ruby.h>
    extern int answer(void);
    void Init_mixed(void) {
      rb_define_const(rb_define_module("Mixed"), "ANSWER", INT2FIX(answer()));
    }
  C
  File.write(File.join(root, 'helper.cpp'), <<~CPP)
    #include "answer.hpp"
    template<class T> T twice(T n) { return n + n; }
    extern "C" int answer(void) { return twice(NUMBER); }
  CPP
  header = File.join(root, 'answer.hpp')
  File.write(header, "#define NUMBER 21\n")
  recipe = CextBuild.recipes(root).fetch(0)
  built = CextBuild.build(recipe, cache: File.join(root, 'cache'))
  declarations = File.read(File.join(built.fetch('directory'), 'declarations.rb'))
  raise 'C++ helper was not linked' unless declarations.include?('__cext_constant("Mixed", "ANSWER", "integer", 42,')
  cc = ENV.fetch('CC', 'cc')
  key = CextBuild.fingerprint(recipe, cc)
  previous = ENV['CXX']
  begin
    ENV['CXX'] = CextRecord.cxx_compiler(Shellwords.split(cc)).shelljoin + ' -DMIXED=1'
    raise 'CXX flags were not fingerprinted' if CextBuild.fingerprint(recipe, cc) == key
  ensure
    ENV['CXX'] = previous
  end
  File.write(header, "#define NUMBER 22\n")
  raise 'C++ header was not fingerprinted' if CextBuild.fingerprint(recipe, cc) == key
end
# A compiler on Windows ends its -M continuations in backslash-CRLF: the
# fingerprint still reads every header the source includes (not a file "\r").
Dir.mktmpdir('spinel-cext-crlf-') do |root|
  source = File.join(root, 'sample.c')
  header = File.join(root, 'answer.h')
  File.write(source, "#include \"answer.h\"\n")
  File.write(header, "#define ANSWER 7\n")
  compiler = File.join(root, 'cc.rb')
  File.write(compiler, <<~'RUBY')
    if ARGV.include?('--version') then puts 'crlf-cc 1'
    else $stdout.binmode; print "spinel_cext: #{ARGV.last} \\\r\n #{File.join(File.dirname(ARGV.last), 'answer.h')}\r\n"
    end
  RUBY
  cc = Shellwords.join([RbConfig.ruby, compiler])
  recipe = {'name' => 'sample', 'init' => 'Init_sample', 'sources' => [source], 'cflags' => [], 'libs' => [], 'require' => 'sample', 'init_imports' => []}
  first = CextBuild.fingerprint(recipe, cc)
  File.write(header, "#define ANSWER 9\n")
  raise 'a header after a backslash-CRLF continuation was not fingerprinted' if CextBuild.fingerprint(recipe, cc) == first
end
Dir.mktmpdir('spinel-cext-build-') do |root|
  File.write(File.join(root, 'spin.toml'), <<~TOML)
    [package]
    name = "build-test"
    [cext.sample]
    init = "Init_sample"
    sources = ["sample.c"]
    require = "sample"
  TOML
  header = File.join(root, 'answer.h')
  File.write(header, "#define ANSWER 7\n")
  source = File.join(root, 'sample.c')
  File.write(source, <<~C)
    #include <ruby.h>
    #include "answer.h"
    static VALUE answer(VALUE self) { (void)self; return INT2FIX(ANSWER); }
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
      rb_define_singleton_method(m, "answer", answer, 0);
    }
  C
  recipe = CextBuild.recipes(root).fetch(0)
  cache = File.join(root, 'cache')
  first = CextBuild.build(recipe, cache: cache)
  # A source glob can include a standalone build tool (rdiscount's mktags.c).
  tool = File.join(root, 'tool.c')
  File.write(tool, 'int main(void) { return 1; }')
  combined = recipe.merge('sources' => [tool, source])
  built = CextBuild.build(combined, cache: cache)
  declarations = File.read(File.join(built.fetch('directory'), 'declarations.rb'))
  raise 'standalone tool displaced Init_sample' unless declarations.include?('BuildSample')
  timestamp = File.mtime(first.fetch('archive'))
  second = CextBuild.build(recipe, cache: cache)
  raise 'cache hit rebuilt the extension' unless first == second && File.mtime(second.fetch('archive')) == timestamp
  flagged = CextBuild.build(recipe, cache: cache, cc: ENV.fetch('CC', 'cc') + ' -DCExtBuildFlag=1')
  raise 'compiler command flags did not invalidate cache' if flagged == first
  File.write(header, "#define ANSWER 9\n")
  changed = CextBuild.build(recipe, cache: cache)
  raise 'included header did not invalidate cache' if changed == first
  bundled = File.join(root, 'bundled')
  libs = ['-lz', File.join(root, 'vendor.a'), '-Wl,-U,_optional_hook', '-Wl,-other']
  CextBuild.bundle(bundled, File.join(bundled, 'out'), [changed.merge('libs' => libs, 'recipe' => recipe)])
  line = File.read(File.join(bundled, 'sample.rb')).lines.last
  raise "wrong bundle link inputs: #{line}" unless line.chomp == '__cext_link("out/sample.a", "z;-Wl,-U,_optional_hook")'
  mt = File.join(changed.fetch('directory'), 'extension_mt.a')
  File.delete(mt)
  CextBuild.build(recipe, cache: cache)
  raise 'missing threaded archive was reused' unless File.file?(mt)
  File.write(source, <<~C)
    #include <ruby.h>
    #include <unistd.h>
    static VALUE pid_value(VALUE self) { (void)self;return LL2NUM(getpid()); }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_singleton_method(m,"pid",pid_value,0);
    }
  C
  native = CextBuild.build(recipe, cache: cache)
  raise 'runtime native import was not retained' unless File.file?(native.fetch('archive'))
  File.write(source, File.read(source).sub('VALUE m=rb_define_module', '(void)getpid(); VALUE m=rb_define_module'))
  begin
    CextBuild.build(recipe, cache: cache)
    raise 'native library call during Init was accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('getpid') && error.message.include?('not allowed during Init')
  end
  File.write(source, <<~C)
    #define _POSIX_C_SOURCE 200809L
    #include <ruby.h>
    #include <string.h>
    #include <errno.h>
    static VALUE error_text(VALUE self) {
      (void)self; char buffer[256];
      (void)strerror_r(EINVAL, buffer, sizeof(buffer));
      return rb_str_new_cstr(buffer);
    }
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
      rb_define_singleton_method(m, "error_text", error_text, 0);
    }
  C
  CextBuild.build(recipe, cache: cache)
  library_source=File.join(root,'library.c')
  library_object=File.join(root,'library.o')
  library_archive=File.join(root,'library.a')
  File.write(library_source,'int native_setup(void){return 7;} int native_runtime(void){return 9;}')
  CextRecord.command('cc','-c',library_source,'-o',library_object)
  CextRecord.command('ar','rcs',library_archive,library_object)
  File.write(source, <<~C)
    #include <ruby.h>
    extern int native_setup(void), native_runtime(void);
    static VALUE runtime(VALUE self) { (void)self;return INT2FIX(native_runtime()); }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_const(m,"SETUP",INT2FIX(native_setup()));
      rb_define_singleton_method(m,"runtime",runtime,0);
    }
  C
  initializer_recipe=recipe.merge('libs'=>[library_archive],'init_imports'=>['native_setup'])
  initialized=CextBuild.build(initializer_recipe,cache:cache)
  manifest=JSON.parse(File.read(File.join(initialized.fetch('directory'),'manifest.json')))
  setup=manifest.fetch('definitions').find { |definition| definition['kind']=='constant' }
  raise 'native initializer was replaced' unless setup.fetch('value').fetch('value')==7
  begin
    CextBuild.build(initializer_recipe.merge('init_imports'=>[]),cache:cache)
    raise 'undeclared native initializer accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('native_setup') && error.message.include?('not allowed during Init')
  end
  File.write(source, <<~C)
    #include <ruby.h>
    static VALUE run(VALUE self, VALUE obj) {
    #ifdef SP_THREADS
      return rb_funcall_passing_block(obj, rb_intern("instance_exec"), 0, NULL);
    #else
      return obj;
    #endif
    }
    void Init_sample(void) { rb_define_module_function(rb_define_module("BuildSample"), "run", run, 1); }
  C
  opened = CextBuild.build(recipe, cache: cache)
  host = JSON.parse(File.read(File.join(opened.fetch('directory'), 'manifest.json'))).fetch('host')
  raise "threaded public call left the host closed: #{host}" unless host == {'closed' => false, 'open' => ['rb_funcall_passing_block']}
  File.write(source, <<~C)
    #include <ruby.h>
    void Init_sample(void) {
      VALUE m = rb_define_module("BuildSample");
    #ifdef SP_THREADS
      rb_define_const(m, "THREADED", Qtrue);
    #else
      rb_define_const(m, "THREADED", Qfalse);
    #endif
    }
  C
  begin
    CextBuild.build(recipe, cache: cache)
    raise 'different Init declarations were accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('declarations differ')
  end
end
Dir.mktmpdir('spinel-cext-feature-') do |root|
  lib = File.join(root, 'lib')
  FileUtils.mkdir_p(lib)
  File.write(File.join(root, 'sample.c'), "#include <ruby.h>\nstatic VALUE answer(VALUE self) { (void)self; return INT2FIX(41); }\n" \
                                          "void Init_sample(void) { rb_define_singleton_method(rb_define_module(\"Sample\"), \"answer\", answer, 0); }\n")
  File.write(File.join(root, 'spin.toml'), "[package]\nname = \"feature-test\"\n[cext.sample]\ninit = \"Init_sample\"\nsources = [\"sample.c\"]\nrequire = \"sample\"\n")
  File.write(File.join(lib, 'sample.rb'), "require \"sample.so\"\nmodule Sample\n  def self.next = answer + 1\nend\n")
  built = CextBuild.build(CextBuild.recipes(root).fetch(0), cache: File.join(root, 'cache'))
  {"require \"sample\"\np Sample.answer, Sample.next\n" => "41\n42\n", "require \"sample.so\"\np Sample.answer\n" => "41\n"}.each do |code, want|
    program = File.join(root, 'program.rb')
    File.write(program, code)
    CextRecord.command(File.join(CextRecord::ROOT, 'bin/spinel'), program, '-I', built.fetch('include'), '-I', lib, '--link', built.fetch('archive'), '-o', File.join(root, 'program'))
    got = CextRecord.command(File.join(root, 'program'))
    raise "#{code}: #{got}" unless got == want
  end
  # a require by a computed name finds the loader too, where the feature has no wrapper
  File.delete(File.join(lib, 'sample.rb'))
  File.write(program = File.join(root, 'program.rb'), "require \"sample\"\n%w[sample sample.so sample.rb].each do |name|\n  p require(name)\nrescue LoadError => e\n  puts e.message\nend\n")
  CextRecord.command(File.join(CextRecord::ROOT, 'bin/spinel'), program, '-I', built.fetch('include'), '-I', lib, '--link', built.fetch('archive'), '-o', File.join(root, 'program'))
  got = CextRecord.command(File.join(root, 'program'))
  raise "computed require: #{got}" unless got == "false\nfalse\ncannot load such file -- sample.rb\n"
  # a wrapper the program was not compiled with is not passed over for the loader
  File.write(File.join(lib, 'sample.rb'), "require \"sample.so\"\n")
  got = CextRecord.command(File.join(root, 'program'))
  raise "wrapper added after the compile: #{got}" unless got == "cannot load such file -- sample\nfalse\ncannot load such file -- sample.rb\n"
  # a name with no room for the whole suffix has no loader
  File.write(File.join(root, 'x.s.rb'), "puts 'x.s'\n")
  File.write(program, "require_relative \"x.s\" if ARGV.size > 5\nbegin\n  require_relative(\"./\" * 2046 + \"x\" + ARGV.join)\nrescue LoadError\n  puts 'none'\nend\n")
  CextRecord.command(File.join(CextRecord::ROOT, 'bin/spinel'), program, '-o', File.join(root, 'program'))
  got = CextRecord.command(File.join(root, 'program'))
  raise "long name: #{got}" unless got == "none\n"
end
puts 'C extension builder: variants, cache, dependencies and Init refusal passed'
