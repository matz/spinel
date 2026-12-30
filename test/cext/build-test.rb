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
  # Data a linked archive defines is read there, during Init and in a method
  File.write(library_source,<<~C)
    typedef struct { int size; const char *name; } options_T;
    const options_T native_options={5,"plain"};
    int native_counter=3;
    int native_table[4];
    int native_runtime(void){return native_counter;}
  C
  CextRecord.command('cc','-c',library_source,'-o',library_object)
  CextRecord.command('ar','rcs',library_archive,library_object)
  File.write(source, <<~C)
    #include <ruby.h>
    typedef struct { int size; const char *name; } options_T;
    extern const options_T native_options;
    extern int native_counter, native_table[4];
    extern int native_runtime(void);
    static VALUE runtime(VALUE self) {
      (void)self; native_counter++; native_table[1]=native_options.size;
      return INT2FIX(native_runtime()*10+native_table[1]);
    }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_const(m,"SIZE",INT2FIX(native_options.size));
      rb_define_const(m,"NAME",rb_str_new_cstr(native_options.name));
      rb_define_singleton_method(m,"runtime",runtime,0);
    }
  C
  data_recipe=recipe.merge('libs'=>[library_archive])
  data=CextBuild.build(data_recipe,cache:cache)
  manifest=JSON.parse(File.read(File.join(data.fetch('directory'),'manifest.json')))
  size=manifest.fetch('definitions').find { |definition| definition['name']=='SIZE' }
  raise 'imported data was not read' unless size.fetch('value').fetch('value')==5
  # ...and refuses without the library, and for a function the sources only name
  begin
    CextBuild.build(recipe,cache:cache)
    raise 'imported data accepted without its library'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('native_options')
  end
  File.write(source, <<~C)
    #include <ruby.h>
    typedef int native_fn(void);
    extern native_fn native_runtime;
    void *native_kept;
    void Init_sample(void) { rb_define_module("BuildSample"); native_kept=(void *)native_runtime; }
  C
  begin
    CextBuild.build(data_recipe,cache:cache)
    raise 'a function was taken for imported data'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('native_runtime') && error.message.include?('imported native data')
  end
  # The data may hold pointers, as long as none leads to code Init could then run unseen
  File.write(source, <<~C)
    #include <ruby.h>
    typedef struct { int size; const void *next; } linked_T;
    extern const linked_T native_linked;
    void Init_sample(void) { rb_define_const(rb_define_module("BuildSample"),"SIZE",INT2FIX(native_linked.size)); }
  C
  leads=lambda do |body,flags=[],strip=nil|
    File.write(library_source,"#include <stdlib.h>\ntypedef struct { int size; const void *next; } linked_T;\n"+body)
    CextRecord.command('cc',*flags,'-c',library_source,'-o',library_object)
    CextRecord.command('strip',strip,library_object) if strip
    CextRecord.command('ar','rcs',library_archive,library_object)
  end
  leads.call("static const char *const names[]={\"a\",\"b\"};\nstatic const linked_T inner={2,names};\nconst linked_T native_linked={5,&inner};\n")
  CextBuild.build(data_recipe,cache:cache)
  hidden="static int hidden(void){return 3;}\nstatic int (*const table[])(void)={0,hidden};\nconst linked_T native_linked={5,table};\n"
  {'hidden'=>hidden,'getenv'=>"const linked_T native_linked={5,(const void *)getenv};\n"}.each do |function,body|
    leads.call(body)
    begin
      CextBuild.build(data_recipe,cache:cache)
      raise "data that leads to #{function} accepted"
    rescue CextBuild::Refusal => error
      raise unless error.message.include?('native_linked') && error.message.include?("leads to #{function}")
    end
  end
  leads.call(hidden)
  CextBuild.build(data_recipe.merge('init_imports'=>['hidden']),cache:cache)
  refused=lambda do |reason,extra={},compiler=ENV.fetch('CC','cc')|
    begin
      CextBuild.build(data_recipe.merge(extra),cache:cache,cc:compiler)
      raise "data accepted: #{reason}"
    rescue CextBuild::Refusal => error
      raise unless error.message.include?('native_linked') && error.message.include?(reason)
    end
  end
  # ...a pointer no alignment shows, one in memory a constructor allocated, and one a stripped archive has no name for,
  # which is not its neighbour's
  leads.call("static int hidden(void){return 3;}\nstruct __attribute__((packed)) packed_T { char c; int (*read)(void); };\nstatic const struct packed_T packed={1,hidden};\nconst linked_T native_linked={5,&packed};\n")
  refused.call('leads to hidden')
  leads.call("static int hidden(void){return 3;}\nlinked_T native_linked={5,0};\n__attribute__((constructor)) static void setup(void){int (**kept)(void)=malloc(sizeof *kept);*kept=hidden;native_linked.next=kept;}\n")
  refused.call('without a name')
  leads.call("int allowed(void){return 2;}\nstatic int hidden(void){return 3;}\nconst linked_T native_linked={5,(const void *)hidden};\n",[],'-x')
  refused.call('is outside the recorder subset','init_imports'=>['allowed'])
  # ...and a constructor that does not end is stopped
  leads.call("const linked_T native_linked={5,0};\n__attribute__((constructor)) static void stuck(void){for(volatile int n=0;;)n=1;}\n")
  begin
    CextBuild.build(data_recipe,cache:cache)
    raise 'an endless constructor was not stopped'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('exceeded 10 seconds')
  end
  unless RUBY_PLATFORM.include?('darwin')
    # (without -fPIC a library function's address is its entry in the program)
    leads.call("const linked_T native_linked={5,(const void *)getenv};\n",['-fno-pic'])
    refused.call('leads to getenv',{},'cc -no-pie')
    CextBuild.build(data_recipe.merge('init_imports'=>['getenv']),cache:cache,cc:'cc -no-pie')
  end
  # ...nor a shared library's, also where the archive's own code has it copied into the program
  leads.call("extern int native_shared;\nint native_runtime(void){return native_shared;}\n")
  shared_source=File.join(root,'shared.c')
  shared_library=File.join(root,RUBY_PLATFORM.include?('darwin') ? 'libshared.dylib' : 'libshared.so')
  File.write(shared_source,"int native_shared=9;\n")
  CextRecord.command('cc','-shared','-fPIC',shared_source,'-o',shared_library)
  File.write(source, <<~C)
    #include <ruby.h>
    extern int native_shared, native_runtime(void);
    static VALUE runtime(VALUE self) { (void)self; return INT2FIX(native_runtime()); }
    void Init_sample(void) {
      VALUE m=rb_define_module("BuildSample");
      rb_define_const(m,"SHARED",INT2FIX(native_shared));
      rb_define_singleton_method(m,"runtime",runtime,0);
    }
  C
  begin
    CextBuild.build(recipe.merge('libs'=>[library_archive,shared_library]),cache:cache)
    raise 'a shared library\'s data accepted'
  rescue CextBuild::Refusal => error
    raise unless error.message.include?('native_shared: imported native data')
  end
  # ...reached through the archive's data as well, and named in init_imports or not
  [[],['-fPIC']].each do |flags|
    leads.call("extern int native_shared;\nint native_runtime(void){return native_shared;}\nconst linked_T native_linked={5,&native_shared};\n",flags)
    File.write(source, <<~C)
      #include <ruby.h>
      typedef struct { int size; const void *next; } linked_T;
      extern const linked_T native_linked;
      extern int native_runtime(void);
      static VALUE runtime(VALUE self) { (void)self; return INT2FIX(native_runtime()); }
      void Init_sample(void) {
        VALUE m=rb_define_module("BuildSample");
        rb_define_const(m,"SHARED",INT2FIX(*(const int *)native_linked.next));
        rb_define_singleton_method(m,"runtime",runtime,0);
      }
    C
    [[],['native_shared']].each do |listed|
      refused.call('leads to native_shared','libs'=>[library_archive,shared_library],'init_imports'=>listed)
    end
  end
  File.write(source, <<~C)
    #include <ruby.h>
    typedef struct { int size; const void *next; } linked_T;
    extern const linked_T native_linked;
    void Init_sample(void) { rb_define_const(rb_define_module("BuildSample"),"SIZE",INT2FIX(native_linked.size)); }
  C
  # The archive's own data stays its own where a shared library reads it too
  unless RUBY_PLATFORM.include?('darwin')
    leads.call("const linked_T native_linked={5,0};\n")
    File.write(shared_source,"extern const int native_linked;\nint native_size(void){return native_linked;}\n")
    CextRecord.command('cc','-shared','-fPIC',shared_source,'-o',shared_library)
    # (the extension calls nothing of the library's, which the linker would leave out)
    CextBuild.build(data_recipe.merge('libs'=>[library_archive,'-Wl,--no-as-needed',shared_library]),cache:cache)
    # A library's variable is no function where it shares a segment with the code
    File.write(shared_source,"extern const int native_shared;\nconst int native_shared=9;\n")
    CextRecord.command('cc','-shared','-fPIC','-Wl,-z,noseparate-code',shared_source,'-o',shared_library)
    leads.call("extern const int native_shared;\nconst linked_T native_linked={5,&native_shared};\n",['-fPIC'])
    [[],['native_shared']].each do |listed|
      refused.call('leads to native_shared','libs'=>[library_archive,shared_library],'init_imports'=>listed)
    end
    # Where a library defines the name as well, Init must read the archive's, with the functions it may not call left out
    File.write(source, <<~C)
      #include <ruby.h>
      extern const int native_linked;
      extern int native_runtime(void);
      static VALUE runtime(VALUE self) { (void)self; return INT2FIX(native_runtime()); }
      void Init_sample(void) {
        VALUE m=rb_define_module("BuildSample");
        rb_define_const(m,"SIZE",INT2FIX(native_linked));
        rb_define_singleton_method(m,"runtime",runtime,0);
      }
    C
    File.write(shared_source,"extern const int native_linked;\nconst int native_linked=9;\n")
    CextRecord.command('cc','-shared','-fPIC',shared_source,'-o',shared_library)
    leads.call("const linked_T native_linked={5,0};\nint native_runtime(void){return 1;}\n")
    refused.call('imported native data','libs'=>[shared_library,library_archive])
    File.write(source, <<~C)
      #include <ruby.h>
      typedef struct { int size; const void *next; } linked_T;
      extern const linked_T native_linked;
      void Init_sample(void) { rb_define_const(rb_define_module("BuildSample"),"SIZE",INT2FIX(native_linked.size)); }
    C
  end
  # A function whose C name starts with an underscore is listed by that name, and by no other
  File.write(shared_source,"int _native_read(void){return 3;}\n")
  CextRecord.command('cc','-shared','-fPIC',shared_source,'-o',shared_library)
  leads.call("extern int _native_read(void);\nconst linked_T native_linked={5,(const void *)_native_read};\n")
  read_recipe=data_recipe.merge('libs'=>[library_archive,shared_library])
  refused.call('leads to _native_read',read_recipe)
  refused.call('leads to _native_read',read_recipe.merge('init_imports'=>['native_read']))
  CextBuild.build(read_recipe.merge('init_imports'=>['_native_read']),cache:cache)
# an operator ID only the threaded variant writes keeps its flag
File.write(source, <<~C)
  #include <ruby.h>
  static VALUE add(VALUE self, VALUE a, VALUE b) {
  #ifdef SP_THREADS
    return rb_funcall(a, '+', 1, b);
  #else
    return Qnil;
  #endif
  }
  void Init_sample(void) {
    VALUE m = rb_define_module("BuildSample");
    rb_define_module_function(m, "add", add, 2);
  }
C
operator = CextBuild.build(recipe, cache: cache)
raise 'threaded operator ID lost' unless File.read(File.join(operator.fetch('directory'), 'declarations.rb')).include?('__cext_operator_ids()')
# a listing only the threaded variant asks for keeps its stub
File.write(source, <<~C)
  #include <ruby.h>
  static VALUE names(VALUE self, VALUE obj) {
  #ifdef SP_THREADS
    return rb_obj_instance_variables(obj);
  #else
    return Qnil;
  #endif
  }
  void Init_sample(void) {
    VALUE m = rb_define_module("BuildSample");
    rb_define_module_function(m, "names", names, 1);
  }
C
listing = CextBuild.build(recipe, cache: cache)
raise 'threaded ivar listing lost' unless File.read(File.join(listing.fetch('directory'), 'declarations.rb')).include?('__cext_stub(10, "instance_variables", 0)')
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
