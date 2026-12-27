require 'fileutils'
require 'tmpdir'
require 'open3'
require_relative '../../tools/cext-record'

ROOT = File.expand_path('../..', __dir__)
def command(*args, env: {}, chdir: ROOT)
  out, err, status = Open3.capture3(env, *args, chdir: chdir)
  raise "#{args.join(' ')} (#{status})\n#{out}#{err}" unless status.success?
  out
end

def compare_api(name, extra = '')
  Dir.mktmpdir('spinel-cext-api-') do |tmp|
    src = File.join(__dir__, name)
    native = File.join(tmp, 'native')
    FileUtils.cp_r(src, native)
    command(RbConfig.ruby, '-rmkmf', '-e', 'create_makefile("sample")', chdir: native)
    command('make', env: CextRecord::MAKE_ENV, chdir: native)
    expected = command(RbConfig.ruby, '--enable-frozen-string-literal', File.join(native, 'program.rb'))
    archive = File.join(tmp, 'sample.a')
    CextRecord.record(name: 'sample', init: 'Init_sample', sources: [File.join(src, 'sample.c')],
      output: File.join(tmp, 'sample.json'), declarations: File.join(tmp, 'sample.rb'), object_archive: archive)
    program = File.join(tmp, 'program.rb')
    File.write(program, File.read(File.join(src, 'program.rb')) + extra)
    exe = File.join(tmp, 'program')
    command(File.join(ROOT, 'bin/spinel'), program, '--link', archive, '-o', exe)
    [{}, {'SPINEL_GC_STRESS' => '1'}, {'SPINEL_GC_MINOR' => '1'}].each do |env|
      actual = command(exe, env: env.merge('SPINEL_GC_VERIFY_GEN' => '1'))
      raise "#{name} differs (#{env})\nexpected:\n#{expected}\nactual:\n#{actual}" unless actual == expected
    end
    puts "#{name}: pass"
  end
end

compare_api('header-api', <<~'RUBY')
  begin
    Sample.invalid
    raise "unsupported format accepted"
  rescue ArgumentError
  end
RUBY
