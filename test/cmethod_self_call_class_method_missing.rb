# A call on self in a class method that no class method answers goes to
# the class-side method_missing of the class self is, written bare, as
# self.m, or sent by a literal name, with a block or without, also in a
# Struct class and in a subclass that inherits the hook.
class Row
  def self.method_missing(name, *args, &blk) = [:row, name, args, blk ? blk.call : nil]
  def self.bare = saved(1)
  def self.on_self = self.saved(2)
  def self.sent = send(:saved, 3)
  def self.sent_self = self.__send__(:saved, 4) { :b }
end
class Plain < Row; end
p Row.bare, Row.on_self, Row.sent, Row.sent_self
p Plain.bare, Plain.sent_self
S = Struct.new(:x)
def S.wrap = send(:kept, 5) { }
def S.method_missing(name, *args) = [:s, name, args]
p S.wrap
