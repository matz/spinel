require 'tmpdir'
require 'fileutils'
require 'open3'
require 'rbconfig'
require_relative '../../tools/cext-record'
ROOT = File.expand_path('../..', __dir__)
def run(*args, env: {})
  out, err, status = Open3.capture3(env, *args)
  raise "#{args.join(' ')}\n#{out}#{err}" unless status.success?
  out
end
WAITING = "42\n4\n10\n4\nTypeError\n1\n"
PARKED = "[500, 500, 500, 500]\n10\n20\n"
Dir.mktmpdir('spinel-cxl-') do |tmp|
  CextRecord.record(name: 'cxl_sample', init: 'Init_cxl_sample',
    libs: [],
    sources: [File.join(ROOT, 'test/cext/threads/sample.c')],
    output: File.join(tmp, 'cxl_sample.json'), declarations: File.join(tmp, 'cxl_sample.rb'),
    object_archive: File.join(tmp, 'cxl_sample.a'))
  source = File.join(tmp, 'program.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/program.rb'), source)
  exe = File.join(tmp, 'program')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', exe)
  [1, 2, 4].each do |workers|
    actual = run(exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected output: #{actual}" unless actual == "80\n"
    stressed = run(exe, env: {'SPINEL_WORKERS' => workers.to_s, 'SPINEL_GC_STRESS' => '1', 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "GC stress changed output: #{stressed}" unless stressed == actual
  end
  source = File.join(tmp, 'interrupt.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/interrupt.rb'), source)
  interrupt_exe = File.join(tmp, 'interrupt')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', interrupt_exe)
  [2, 4].each do |workers|
    actual = run(interrupt_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected interrupt output: #{actual}" unless actual == "kill ensured\ninterrupted\nraise ensured\n1\n"
  end
  source = File.join(tmp, 'parked.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/parked.rb'), source)
  parked_exe = File.join(tmp, 'parked')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', parked_exe)
  [1, 2, 4].each do |workers|
    actual = run(parked_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected parked output: #{actual}" unless actual == PARKED
  end
  source = File.join(tmp, 'schednames.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/schednames.rb'), source)
  names_exe = File.join(tmp, 'schednames')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', names_exe)
  names = run(names_exe)
  raise 'GC stress changed class handles' unless run(names_exe, env: {'SPINEL_GC_STRESS' => '1'}) == names
  source = File.join(tmp, 'waiting.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/waiting.rb'), source)
  waiting_exe = File.join(tmp, 'waiting')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', waiting_exe)
  [1, 2, 4].each do |workers|
    actual = run(waiting_exe, env: {'SPINEL_WORKERS' => workers.to_s})
    raise "unexpected callback output: #{actual}" unless actual == WAITING
    stressed = run(waiting_exe, env: {'SPINEL_WORKERS' => workers.to_s, 'SPINEL_GC_STRESS' => '1', 'SPINEL_GC_VERIFY_GEN' => '1'})
    raise "GC stress changed callback output: #{stressed}" unless stressed == actual
  end
  source = File.join(tmp, 'launch.rb')
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/launch.rb'), source)
  launch = File.join(tmp, 'launch')
  run(File.join(ROOT, 'bin/spinel'), source, '--link', File.join(tmp, 'cxl_sample.a'), '-o', launch)
  expected = "Thread\ntrue\n42\nin the thread\n42\n"
  [1, 2, 4].each do |workers|
    actual = run(launch, env: {'SPINEL_WORKERS' => workers.to_s, 'SPINEL_GC_STRESS' => '1'})
    raise "unexpected thread result: #{actual}" unless actual == expected
  end
  native = File.join(tmp, 'native'); FileUtils.mkdir_p(native)
  FileUtils.cp(File.join(ROOT, 'test/cext/threads/sample.c'), File.join(native, 'cxl_sample.c'))
  %w[program interrupt parked schednames waiting launch].each do |name|
    FileUtils.cp(File.join(ROOT, "test/cext/threads/#{name}.rb"), File.join(native, "#{name}.rb"))
  end
  Dir.chdir(native) do
    run(RbConfig.ruby, '-rmkmf', '-e', 'create_makefile("cxl_sample")')
    run('make', env: CextRecord::MAKE_ENV)
    raise 'CRuby serialization differs' unless run(RbConfig.ruby, 'program.rb') == "80\n"
    raise 'CRuby interruption differs' unless run(RbConfig.ruby, 'interrupt.rb') == "kill ensured\ninterrupted\nraise ensured\n1\n"
    raise 'CRuby class handles differ' unless run(RbConfig.ruby, 'schednames.rb') == names
    raise 'CRuby callback differs' unless run(RbConfig.ruby, 'waiting.rb') == WAITING
    raise 'CRuby thread result differs' unless run(RbConfig.ruby, 'launch.rb') == expected
    raise 'CRuby parked differs' unless run(RbConfig.ruby, 'parked.rb') == PARKED
  end
end
puts 'CXL threaded bridge: CRuby oracle and GC stress passed'
