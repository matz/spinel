# `file&.map { }` of a nil handle is nil, and its arguments are not evaluated.
require "tmpdir"
PATH = File.join(Dir.tmpdir, "spinel_safe_nav_file_#{Process.pid}")
File.write(PATH, "a\nb\n")
def maybe(f) = f ? File.open(PATH) : nil
p maybe(false)&.map { |l| l.size }
p maybe(true)&.map { |l| l.size }
p maybe(false)&.first
p maybe(true)&.first
p maybe(false)&.sort
p maybe(nil)&.select { |l| l > "a" }, maybe(1)&.select { |l| l > "a\n" }
p maybe(nil)&.each_slice((puts "no"; 2))&.to_a
p maybe(1)&.each_with_index&.to_a
p maybe(nil)&.inject { |a, b| a + b }, maybe(1)&.inject { |a, b| a + b }
p maybe(nil)&.include?("a\n"), maybe(1)&.include?("a\n")
begin; maybe(nil).map { |l| l }; rescue NoMethodError => x; p x.class; end
File.delete(PATH)
