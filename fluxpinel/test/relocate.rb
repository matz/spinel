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
# failure that only the paths show. Run three ways: a tree with the kit, a
# tree whose path has a space (the kit's flags reach the shell), and a tree
# without the kit, where the binary takes the kit of the build as it is.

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
# Moves the binary and the files it reads to TMP/NAME; with kit, the build
# kit too, its compiler a script that writes its arguments down.
def moved(spinel, fluxpinel, rel, kit, tmp, name, failed, with_kit:)
  tree = File.join(tmp, name)
  exe = File.join(tree, rel)
  FileUtils.mkdir_p(File.dirname(exe))
  FileUtils.cp(fluxpinel, exe)
  %w[builtins packages/io fluxpinel/lib].each do |d|
    FileUtils.mkdir_p(File.dirname(File.join(tree, d)))
    FileUtils.cp_r(File.join(spinel, d), File.join(tree, d))
  end
  # (the headers of the kit only with the kit: without it, an ffi_source compiles with the build's own flags,
  # which name the checkout's headers, not the tree's)
  if with_kit
    FileUtils.mkdir_p(File.join(tree, "lib"))
    Dir.glob(File.join(spinel, "lib/*.h")).each { |h| FileUtils.cp(h, File.join(tree, "lib")) }
  end
  slug = name.tr(" ", "_")   # (the compiler's path is the kit's as written: no space in it)
  log = File.join(tmp, "#{slug}.cc.log")
  if with_kit
    cc = File.join(tmp, "#{slug}.cc.sh")
    conf = File.read(kit)
    real_cc = conf[/^cc=(.*)$/, 1].to_s
    File.write(cc, "#!/bin/sh\nprintf '%s\\n' \"$@\" >> '#{log}'\nexec #{real_cc} \"$@\"\n")
    File.chmod(0o755, cc)
    # (a path that holds the checkout's letters inside it is no path of the checkout: it stays as it is)
    conf = conf.sub(/^cflags=(.*)$/) { "cflags=#{$1} -I/nonexistent#{spinel}/include -I/toolchains-I#{spinel}/include" }
    File.write(File.join(File.dirname(exe), "kit.conf"), conf.sub(/^cc=.*$/) { "cc=#{cc}" })
  end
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
  env = { "FLUXPINEL_CACHE" => File.join(tmp, "#{slug}.cache") }
  out, err, st = Open3.capture3(env, exe, "--disable-gems", "-e", program, chdir: tmp)
  lines = out.lines.map(&:chomp)
  failed << "#{name}: status #{st.exitstatus}: #{err.strip}" unless st.success?
  { "io/buffer" => "packages/io/io/buffer.rb", "forwardable" => "fluxpinel/lib/forwardable.rb",
    "rbconfig" => "builtins/rbconfig.rb" }.each_with_index do |(f, path), i|
    failed << "#{name}: #{f} from #{lines[i].inspect}, not #{tree}/#{path}" unless lines[i] == "#{tree}/#{path}"
  end
  failed << "#{name}: RbConfig.ruby #{lines[3].inspect}, not #{exe}" unless lines[3] == exe
  failed << "#{name}: ffi_source answered #{lines[4].inspect}" unless lines[4] == "42"
  return unless with_kit
  args = File.exist?(log) ? File.read(log).lines.map(&:chomp) : []
  failed << "#{name}: the kit's compiler did not run" if args.empty?
  # (and a -I inside a path, `-I/toolchains-I<checkout>`, is no flag: the path stays too)
  inner = ["-I/nonexistent#{spinel}/include", "-I/toolchains-I#{spinel}/include"]
  inner.each do |i|
    failed << "#{name}: a path holding the checkout's letters was rewritten (#{i}):\n#{args.join("\n")}" unless args.include?(i)
  end
  # (the checkout as a whole value too: -DFX_ROOT='"<checkout>"')
  failed << "#{name}: the kit's flags name the checkout:\n#{args.join("\n")}" if (args - inner).any? { |a| a.include?(spinel) }
  failed << "#{name}: the kit's flags do not name the tree as one argument:\n#{args.join("\n")}" unless args.include?("-I#{tree}/lib")
end

Dir.mktmpdir("fx-relocate") do |tmp|
  tmp = File.realpath(tmp)
  moved(spinel, fluxpinel, rel, kit, tmp, "tree", failed, with_kit: true)
  moved(spinel, fluxpinel, rel, kit, tmp, "spinel copy", failed, with_kit: true)
  moved(spinel, fluxpinel, rel, kit, tmp, "nokit", failed, with_kit: false)
end
if failed.empty?
  puts "ok a moved Fluxpinel reads its tree (with the kit, with a space in its path, and without the kit)"
else
  failed.each { |f| puts "NG #{f}" }
  exit 1
end
