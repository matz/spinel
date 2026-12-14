# --emit-rbs writes Object's methods in one `class Object` block: a def of a
# reopened Object, a def of Kernel and a top-level def are each Object's, and
# a top-level def of an Object method's name is another version of it.
# main's own `def self.kind` is no version of Object's `def self.kind`.
class Object
  def label(x) = x.to_s
  def self.kind = 1
end
module Kernel
  def shout(s) = s.upcase
end
p label(1)
p shout("x")
def label(x) = x * 2
p label(3)
def twice(x) = x + x
p twice(4)
def self.kind = "main"
p Object.kind, kind
