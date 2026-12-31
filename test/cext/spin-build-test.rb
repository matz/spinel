require 'tmpdir'
require 'fileutils'
require 'open3'
ROOT = File.expand_path('../..', __dir__)
Dir.mktmpdir('spinel-spin-cext-') do |project|
  FileUtils.mkdir_p(File.join(project, 'bin'))
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/sample.c'), File.join(project, 'sample.c'))
  File.write(File.join(project, 'native.c'), 'int unused_pkgconfig_probe(void) { return 1; }')
  File.write(File.join(project, 'helper.src'), 'int build_probe(void) { return 7; }')
  run_cc = ENV.fetch('CC', 'cc').split
  _out, error, status = Open3.capture3(*run_cc, '-x', 'c', '-c', File.join(project, 'helper.src'), '-o', File.join(project, 'system.o'))
  raise error unless status.success?
  _out, error, status = Open3.capture3('ar', 'rcs', File.join(project, 'system.a'), File.join(project, 'system.o'))
  raise error unless status.success?
  FileUtils.mkdir_p(File.join(project, 'vendor'))
  FileUtils.cp(File.join(project, 'helper.src'), File.join(project, 'vendor/helper.src'))
  File.write(File.join(project, 'vendor/build.sh'), "mkdir -p lib\n${CC:-cc} -x c -c helper.src -o lib/probe.o\nar rcs lib/probe.a lib/probe.o\n")
  program = File.read(File.join(ROOT, 'test/cext/threads/program.rb')).sub('require_relative', 'require')
  File.write(File.join(project, 'bin/main.rb'), program)
  File.write(File.join(project, 'spin.toml'), <<~TOML)
    [package]
    name = "cext-project"
    sources = ["native.c"]
    [[build]]
    workdir = "vendor"
    command = "sh build.sh"
    artifacts = ["lib/probe.a"]
    [native]
    pkg_config = ["spinel_missing_pkgconfig_fixture"]
    libs = [#{File.join(project, 'system.a').dump}, "${build.out}/lib/probe.a"]
    [cext.cxl_sample]
    init = "Init_cxl_sample"
    sources = ["sample.c"]
    libs = ["${build.out}/lib/probe.a"]
  TOML
  env = {'SPIN_NATIVE_CACHE' => File.join(project, 'cache'), 'SPINEL_WORKERS' => '4', 'SPIN_ALLOW_NATIVE_BUILD' => '1'}
  spin = File.join(ROOT, 'bin/spin')
  flags, error, status = Open3.capture3(env, spin, 'flags', chdir: project)
  raise "flags failed: #{error}" unless status.success?
  raise 'extension source was treated as undeclared native C' if error.include?('not named by')
  raise 'missing pkg-config metadata did not warn' unless error.include?('compiling without its flags')
  raise 'extension archive missing from flags' unless flags.include?('extension.a')
  out, error, status = Open3.capture3(env, spin, 'run', 'main', chdir: project)
  raise "spin run failed: #{out}#{error}" unless status.success?
  raise "wrong output: #{out}" unless out.lines.last == "80\n"
  out, error, status = Open3.capture3(env, spin, 'run', 'main', chdir: project)
  raise "cached spin run failed: #{out}#{error}" unless status.success? && out.lines.last == "80\n"
end
Dir.mktmpdir('spinel-spin-gem-') do |dir|
  project = File.join(dir, 'app')
  gem = File.join(dir, 'counted')
  FileUtils.mkdir_p([File.join(project, 'bin'), File.join(gem, 'lib/counted'), File.join(gem, 'ext/counted')])
  File.write(File.join(gem, "setup.rb"), "abort \"installer\"\n")
  File.write(File.join(gem, 'lib/counted.rb'), <<~RUBY)
    require "counted/version"
    require "counted/counted"
    module Counted
      def self.twice(text) = 2 * vowels(text)
    end
  RUBY
  File.write(File.join(gem, 'lib/counted/version.rb'), "module Counted\n  VERSION = \"1.2.3\"\nend\n")
  File.write(File.join(gem, 'ext/counted/extconf.rb'), <<~RUBY)
    require "mkmf"
    create_makefile("counted/counted")
  RUBY
  File.write(File.join(gem, 'ext/counted/counted.c'), <<~C)
    #include <ruby.h>
    static VALUE vowels(VALUE self, VALUE text) {
      const char *s = StringValueCStr(text);
      int n = 0;
      for (; *s; s++) if (strchr("aeiou", *s)) n++;
      return INT2NUM(n);
    }
    void Init_counted(void) { rb_define_module_function(rb_define_module("Counted"), "vowels", vowels, 1); }
  C
  File.write(File.join(project, 'spin.toml'), "[package]\nname = \"app\"\n[dependencies]\ncounted = { path = \"../counted\" }\n")
  File.write(File.join(project, 'bin/app.rb'), "require \"counted\"\np Counted::VERSION, Counted.vowels(\"banana\"), Counted.twice(\"tree\")\n")
  env = {'SPIN_ALLOW_NATIVE_BUILD' => '1', 'SPIN_NATIVE_CACHE' => File.join(dir, 'cache')}
  out, error, status = Open3.capture3(env, File.join(ROOT, 'bin/spin'), 'run', chdir: project)
  raise "a gem's directory as a dependency: #{out}#{error}" unless status.success?
  raise "a gem's directory as a dependency: wrong output #{out}" unless out.end_with?("\"1.2.3\"\n3\n4\n")
  FileUtils.mkdir_p(File.join(project, 'test'))
  test = File.join(project, 'test/version.rb')
  File.write(test, "require 'counted/version'\nputs Counted::VERSION\n")
  out, error, status = Open3.capture3(env, File.join(ROOT, 'bin/spin'), 'test', '--regen', chdir: project)
  raise "gem test snapshot failed: #{out}#{error}" unless status.success? && File.read(test + '.expected') == "1.2.3\n"
end
puts 'spin C extension build: declarations, threaded linking, cached run and a gem as a dependency passed'
