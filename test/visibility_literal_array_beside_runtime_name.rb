# A visibility word with a literal Array of names in a class method
# (`private([:a, :b])`) stays the load record's version of each name, as one
# with literal names does, in a program that also has a visibility edit by a
# name the run gives on another class: the calls before the word runs reach
# the methods and those after raise NoMethodError. A call that edit may
# close raises where it ran, inside a `rescue` modifier around the call too.
class J
  def ja = :ja
  def jb = :jb
  def self.hide = private([:ja, :jb])
  def self.open = public(["ja", "jb"])
end
class K
  def kc = :kc
  def kd = :kd
  def self.hide_by(name) = private(name)
end
def chk(tag, j, k)
  p [tag, (j.ja rescue $!.class), (j.jb rescue $!.class), j.respond_to?(:ja), J.private_method_defined?(:jb)]
  p [tag, (k.kc rescue $!.class), (k.kd rescue $!.class), k.respond_to?(:kc), K.private_method_defined?(:kc)]
end
j = J.new
k = K.new
chk(:before, j, k)
J.hide
chk(:hidden, j, k)
K.hide_by([:kc, :kd][0])
chk(:by_name, j, k)
J.open
chk(:opened, j, k)
