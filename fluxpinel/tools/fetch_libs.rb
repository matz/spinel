# fetch_libs.rb -- the Ruby libraries of --irb, at the versions of
# IRB_LIBS, into deps/libs.
#
# Usage: ruby tools/fetch_libs.rb LIST OUT SPINEL PATCH
#
# LIST is IRB_LIBS: one library on a line, as "name version sha256". The
# tool fetches NAME-VERSION.gem from rubygems.org, stops when the SHA-256
# of the file is not the one of the line, and puts the files of the gem in
# OUT/NAME. The file OUT/NAME/.stamp holds the line: a library that has
# the stamp of its line stays as it is.
#
# prism is not in LIST. spinel fetches the whole gem of prism into
# SPINEL/vendor/prism, at the version PRISM_VERSION of its Makefile, and
# Fluxpinel links the C library of that directory. The tool copies lib and
# include of that directory to OUT/prism, so the Ruby library and the C
# library are one version, and applies PATCH (patches/prism_ffi.patch):
# lib/prism/ffi.rb then reads the C functions from the process that runs
# it, not from a shared library of the gem.

require "digest"
require "fileutils"
require "tmpdir"

# The Makefile of spinel has UTF-8 text: read it so under any locale (a
# shell with no LANG reads files as US-ASCII).
Encoding.default_external = Encoding::UTF_8

list, out, spinel, patch = ARGV
abort "usage: ruby tools/fetch_libs.rb LIST OUT SPINEL PATCH" unless patch

def sh(*cmd, **opts)
  system(*cmd, **opts) or abort "fetch_libs: #{cmd.join(' ')} failed"
end

# true when dir holds the library of this stamp
def current?(dir, stamp)
  File.exist?(File.join(dir, ".stamp")) && File.read(File.join(dir, ".stamp")) == stamp
end

# Put the directory made at tmp in the place of dir, with the stamp.
def install(tmp, dir, stamp)
  File.write(File.join(tmp, ".stamp"), stamp)
  FileUtils.rm_rf(dir)
  FileUtils.mkdir_p(File.dirname(dir))
  FileUtils.mv(tmp, dir)
end

File.readlines(list, chomp: true).each do |line|
  next if line.empty? || line.start_with?("#")
  name, version, sha = line.split
  abort "fetch_libs: #{list}: #{line.inspect} is not \"name version sha256\"" unless sha
  dir = File.join(out, name)
  stamp = "#{line}\n"
  next if current?(dir, stamp)
  Dir.mktmpdir("fetch_libs") do |tmp|
    gem = File.join(tmp, "#{name}-#{version}.gem")
    puts "fetch_libs: #{name} #{version} from rubygems.org"
    sh("curl", "-sfL", "-o", gem, "https://rubygems.org/gems/#{name}-#{version}.gem")
    got = Digest::SHA256.file(gem).hexdigest
    abort "fetch_libs: #{name}-#{version}.gem has the SHA-256 #{got}, not #{sha}" unless got == sha
    data = File.join(tmp, "data")
    FileUtils.mkdir_p(data)
    # Relative names under chdir: a tar of MSYS reads the "C:" of a
    # Windows path as the name of a remote host.
    sh("tar", "-xf", File.basename(gem), "data.tar.gz", chdir: tmp)
    sh("tar", "-xzf", "../data.tar.gz", chdir: data)
    abort "fetch_libs: #{name}-#{version}.gem has no lib directory" unless File.directory?(File.join(data, "lib"))
    install(data, dir, stamp)
  end
end

# prism: the version of the spinel checkout, and the patch
vendor = File.join(spinel, "vendor/prism")
abort "fetch_libs: no #{vendor}/lib: build spinel first (make deps)" unless File.directory?(File.join(vendor, "lib"))
version = File.read(File.join(spinel, "Makefile"))[/^PRISM_VERSION\s*\?=\s*(\S+)/, 1]
abort "fetch_libs: no PRISM_VERSION in #{spinel}/Makefile" unless version
dir = File.join(out, "prism")
stamp = "prism #{version} patch #{Digest::SHA256.file(patch).hexdigest}\n"
unless current?(dir, stamp)
  Dir.mktmpdir("fetch_libs") do |tmp|
    data = File.join(tmp, "data")
    FileUtils.mkdir_p(data)
    puts "fetch_libs: prism #{version} from #{vendor}"
    %w[lib include LICENSE.md].each { |f| FileUtils.cp_r(File.join(vendor, f), data) }
    sh("patch", "-s", "-p1", "-d", data, "-i", File.expand_path(patch))
    install(data, dir, stamp)
  end
end
