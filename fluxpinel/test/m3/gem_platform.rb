# Gem::Platform: a platform string in its parts
def show(arch)
  p1 = Gem::Platform.new(arch)
  if p1.is_a?(String)
    p [arch, p1]
  else
    p [arch, p1.cpu, p1.os, p1.version, p1.to_a, p1.to_s]
  end
rescue => e
  p [arch, e.class, e.message]
end

p Gem::Platform::RUBY
[
  "x86_64-linux", "x86_64-linux-gnu", "x86_64-linux-musl", "aarch64-linux", "arm-linux-gnueabihf", "arm64-darwin-27",
  "arm64-darwin27", "x86_64-darwin19", "universal-darwin", "universal-darwin-8", "x64-mingw-ucrt", "x64-mingw32",
  "x86-mingw32", "java", "jruby", "universal-java-17", "i686-linux", "i386-mswin32-80", "mswin64_140", "x86_64-freebsd14",
  "x86_64-openbsd7.6", "x86_64-netbsdelf", "sparc-solaris2.11", "wasm32-wasi", "dalvik34", "dotnet8.0", "cygwin",
  "macruby", "powerpc-aix7", "x86_64-linux-", "nonsense", "ruby", "", nil,
  ["x86_64", "linux", "musl"], 5, :linux,
].each { |a| show(a) }

a = Gem::Platform.new("x86_64-linux")
b = Gem::Platform.new(a)
p [a == b, a.eql?(b), a.hash == b.hash, a.equal?(b), a != b]
p [a == "x86_64-linux", a == Gem::Platform.new("x86_64-linux-musl"), { a => 1 }[b]]
p b.to_a, [a].include?(b), [a, b].uniq.size

pairs = [
  ["x86_64-linux", "x86_64-linux-gnu"], ["x86_64-linux", "x86_64-linux-musl"], ["x86_64-linux-musl", "x86_64-linux"],
  ["arm-linux", "armv7-linux"], ["universal-darwin", "arm64-darwin-27"], ["arm64-darwin", "arm64-darwin-27"],
  ["arm64-darwin-26", "arm64-darwin-27"], ["universal-mingw32", "x64-mingw-ucrt"], ["x86_64-linux", "aarch64-linux"],
  ["arm-linux-musl", "arm-linux-musleabihf"], ["java", "universal-java-17"],
]
pairs.each { |x, y| p [x, y, Gem::Platform.new(x) === Gem::Platform.new(y)] }
p a === "x86_64-linux"

# the two engines name their platforms differently
here = Gem::Platform.local
p here.class, here == Gem::Platform.new(RUBY_PLATFORM), Gem::Platform.local.equal?(here)
p here.os == Gem::Platform.new(RUBY_PLATFORM).os, Gem::Platform.new("current") == here
here.cpu = "other"
p here.cpu, here.to_s.start_with?("other-")
