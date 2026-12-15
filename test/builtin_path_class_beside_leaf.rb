# A class under a builtin (`class String::Helper`) and a class of the same
# leaf elsewhere are two classes: in the same module body, at the top
# level, or under another builtin. The compiler used to refuse the first
# two shapes, since it kept the class under the body it was written in.

module M
  LIMIT = 2
  class String::Helper
    def w = :string
    def limit = LIMIT
  end
  class Helper
    def w = :m
    def limit = LIMIT + 1
  end
  def self.all = [String::Helper.new.w, Helper.new.w]
end
p String::Helper.new.w, M::Helper.new.w, M.all
p String::Helper.new.limit, M::Helper.new.limit
p String::Helper.name, M::Helper.name
p M.const_defined?(:Helper), String.const_defined?(:Helper)
p M.const_get(:Helper).new.w, String.const_get(:Helper).new.w

class Array::Helper
  def w = :array
end
class Helper
  def w = :top
end
p Array::Helper.new.w, Helper.new.w, String::Helper.new.w
p [Array::Helper, Helper, String::Helper, M::Helper].map(&:name)
p Array.const_get(:Helper).new.w, Object.const_get(:Helper).new.w

o = String::Helper.new
p o.is_a?(String::Helper), o.is_a?(M::Helper), o.is_a?(Helper), String::Helper === o, Helper === o
p(case o when Helper then :top when M::Helper then :m when Array::Helper then :array when String::Helper then :string end)
h = { String::Helper => 1, Array::Helper => 2, Helper => 3, M::Helper => 4 }
p h.size, h[String::Helper], h[Helper]

# modules, and an exception class under each of two builtins
module Comparable::Ext; def ext = :comparable; end
module Enumerable::Ext; def ext = :enumerable; end
module Outer; module Ext; def ext = :outer; end; end
class A; include Comparable::Ext; end
class B; include Enumerable::Ext; end
class C; include Outer::Ext; end
p A.new.ext, B.new.ext, C.new.ext, A.include?(Outer::Ext), defined?(Ext)

class Hash::Err < StandardError; end
class Array::Err < StandardError; end
class Err < StandardError; end
def t(k)
  raise k, "m"
rescue Hash::Err
  :hash
rescue Array::Err
  :array
rescue Err
  :top
end
p t(Hash::Err), t(Array::Err), t(Err), Hash::Err.ancestors.take(2)
