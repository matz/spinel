# Kernel#fork when fork(2) fails, with an OS fork seam in child processes.
require "tmpdir"
require "shellwords"
root = File.expand_path("..", __dir__)
compiler = File.expand_path(ARGV[0] || "bin/spinel")
reference = ENV["REF_RUBY"] || RbConfig.ruby
source = root + "/tools/fixtures/fork_fail.rb"
darwin = RUBY_PLATFORM.include?("darwin")
unless darwin || RUBY_PLATFORM.include?("linux")
  puts "process-fork-fail-test: skipped (requires macOS or Linux fork interposition)"
  exit
end
Dir.mktmpdir("spinel-fork-") do |dir|
  shim = dir + (darwin ? "/fork.dylib" : "/fork.so")
  cc = Shellwords.split(ENV["CC"] || "cc")
  args = darwin ? ["-dynamiclib"] : ["-shared", "-fPIC"]
  args += ["-O2", root + "/tools/fixtures/fork_interpose.c", "-o", shim]
  args << "-ldl" unless darwin
  abort "process-fork-fail-test: FAIL (shim build)" unless system(*cc, *args)
  binaries = []
  [["default", []], ["promote", ["--int-overflow=promote"]]].each do |mode, flags|
    binary = dir + "/" + mode
    log = dir + "/" + mode + ".log"
    unless system(compiler, *flags, source, "-o", binary, out: log, err: log)
      abort "process-fork-fail-test: FAIL (#{mode} compilation; #{File.read(log).lines.first})"
    end
    binaries << [mode, binary]
  end
  count = 0
  # ENOMEM each time raises; one ENOMEM is retried after a collection, and
  # one EAGAIN after a second's sleep; EPERM raises at once
  [[Errno::ENOMEM, -1], [Errno::ENOMEM, 1], [Errno::EAGAIN, 1], [Errno::EPERM, -1]].each do |err, fails|
    [nil, "1"].each do |thread|
      env = {darwin ? "DYLD_INSERT_LIBRARIES" : "LD_PRELOAD" => shim,
             "SPINEL_TEST_FORK_ERRNO" => err::Errno.to_s, "SPINEL_TEST_FORK_FAILS" => fails.to_s,
             "SPINEL_TEST_FORK_THREAD" => thread}
      expected = IO.popen(env, [reference, "--enable-frozen-string-literal", source], &:read)
      abort "process-fork-fail-test: FAIL (CRuby oracle)" unless $?.success? && expected.start_with?("block: ")
      if err == Errno::ENOMEM && fails < 0 && !thread && expected != File.binread(source + ".expected")
        abort "process-fork-fail-test: FAIL (recorded CRuby output)"
      end
      binaries.each do |mode, binary|
        [false, true].each do |stress|
          next if stress && mode != "default"
          actual = IO.popen(env.merge("SPINEL_GC_STRESS" => stress ? "1" : nil), [binary], &:read)
          unless $?.success? && actual == expected
            abort "process-fork-fail-test: FAIL (#{err}, fails=#{fails}, thread=#{!!thread}, #{mode}, stress=#{stress})"
          end
          count += 1
        end
      end
    end
  end
  puts "process-fork-fail-test: #{count} CRuby comparisons pass"
end
