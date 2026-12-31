# Gem::Platform.local names the platform of the program
pl = Gem::Platform.local
puts pl.to_a == Gem::Platform.new(RUBY_PLATFORM).to_a
m = Gem::Platform.new("arm64-darwin-23")
p m.cpu, m.os, m.to_s
p m == Gem::Platform.new("arm64-darwin-23"), m == Gem::Platform.new("x86_64-linux")
p Gem::Platform::RUBY
# the OS and its version, by RubyGems' rule for each OS
%w[x64-mingw32 x64-mingw-ucrt x86_64-freebsd13.2 arm64-darwin23 x86_64-linux x86_64-linux-musl
   x86-linux-gnu2 x86-linux-2 aarch64-linux-android wasm32-wasi i686-linux java jruby java17 java1.8
   universal-java17 x86-mswin32-60 mswin32_60 x86_64-openbsd7.4].each do |n|
  pl = Gem::Platform.new(n)
  puts "#{n}: #{pl.to_a.inspect} #{pl}"
end
p Gem::Platform.new(Gem::Platform::CURRENT) == Gem::Platform.local
p Gem::Platform.local.respond_to?(:split_os)
p Gem::Platform.new(Gem::Platform::RUBY), Gem::Platform.new(nil), Gem::Platform.new("")
a = Gem::Platform.new("x86_64-linux")
b = Gem::Platform.new("x86_64-linux")
c = Gem::Platform.new("arm64-darwin23")
h = { a => :linux }
p a.eql?(b), a.eql?(c), a.hash == b.hash, h[b], h[c], [a, b, c].uniq.size
