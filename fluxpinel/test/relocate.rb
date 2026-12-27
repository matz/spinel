# relocate.rb -- a Fluxpinel that moved with the files of its checkout (a
# copy of the tree, or an archive of it unpacked on another machine) reads
# them from the tree it is in: a package of spinel, a builtin, a file of
# lib/ of Fluxpinel, and the build kit, whose compiler flags for an
# ffi_source name the same tree.
#
# Usage: ruby test/relocate.rb FLUXPINEL SPINEL
#
# The tree is a copy of what the program reads, in a directory of its own.
# The checkout stays where it is, so a file read from the checkout is a
# failure that only the paths show.

require "fileutils"
require "open3"
require "tmpdir"

abort "usage: ruby test/relocate.rb FLUXPINEL SPINEL" unless ARGV.size == 2
fluxpinel, spinel = ARGV.map { |a| File.realpath(a) }
rel = fluxpinel.delete_prefix("#{spinel}/")
if rel == fluxpinel # (a build outside the checkout, as of a source archive, does not move)
  puts "skip relocate.rb: #{fluxpinel} is not in #{spinel}"
  exit
end
kit = File.join(File.dirname(fluxpinel), "kit.conf")
abort "relocate.rb: no #{kit} (make all)" unless File.file?(kit)

failed = []
Dir.mktmpdir("fx-relocate") do |tmp|
  tmp = File.realpath(tmp)
  tree = File.join(tmp, "tree")
  exe = File.join(tree, rel)
  FileUtils.mkdir_p(File.dirname(exe))
  FileUtils.cp(fluxpinel, exe)
  %w[builtins packages/io fluxpinel/lib].each do |d|
    FileUtils.mkdir_p(File.dirname(File.join(tree, d)))
    FileUtils.cp_r(File.join(spinel, d), File.join(tree, d))
  end
  FileUtils.mkdir_p(File.join(tree, "lib"))
  Dir.glob(File.join(spinel, "lib/*.h")).each { |h| FileUtils.cp(h, File.join(tree, "lib")) }
  # the kit's compiler, through a script that writes its arguments down
  log = File.join(tmp, "cc.log")
  cc = File.join(tmp, "cc.sh")
  conf = File.read(kit)
  real_cc = conf[/^cc=(.*)$/, 1].to_s
  File.write(cc, "#!/bin/sh\nprintf '%s\\n' \"$@\" >> '#{log}'\nexec #{real_cc} \"$@\"\n")
  File.chmod(0o755, cc)
  File.write(File.join(File.dirname(exe), "kit.conf"), conf.sub(/^cc=.*$/) { "cc=#{cc}" })

  program = <<~RUBY
    require "io/buffer"
    require "forwardable"
    require "rbconfig"
    %w[io/buffer forwardable rbconfig].each { |f| puts $LOADED_FEATURES.find { |l| l.end_with?("/\#{f}.rb") }.to_s }
    puts RbConfig.ruby
    module Moved
      ffi_source "long moved_twice(long n) { return 2 * n; }"
      ffi_func :moved_twice, [:long], :long
    end
    p Moved.moved_twice(21)
  RUBY
  env = { "FLUXPINEL_CACHE" => File.join(tmp, "cache") }
  out, err, st = Open3.capture3(env, exe, "--disable-gems", "-e", program, chdir: tmp)
  lines = out.lines.map(&:chomp)
  failed << "status #{st.exitstatus}: #{err.strip}" unless st.success?
  { "io/buffer" => "packages/io/io/buffer.rb", "forwardable" => "fluxpinel/lib/forwardable.rb",
    "rbconfig" => "builtins/rbconfig.rb" }.each_with_index do |(name, path), i|
    failed << "#{name} from #{lines[i].inspect}, not #{tree}/#{path}" unless lines[i] == "#{tree}/#{path}"
  end
  failed << "RbConfig.ruby #{lines[3].inspect}, not #{exe}" unless lines[3] == exe
  failed << "ffi_source answered #{lines[4].inspect}" unless lines[4] == "42"
  args = File.exist?(log) ? File.read(log) : ""
  failed << "the kit's compiler did not run" if args.empty?
  failed << "the kit's flags name the checkout:\n#{args}" if args.include?("#{spinel}/")
  failed << "the kit's flags do not name the tree:\n#{args}" unless args.include?("-I#{tree}/lib")
end
if failed.empty?
  puts "ok a moved Fluxpinel reads its tree"
else
  failed.each { |f| puts "NG #{f}" }
  exit 1
end
