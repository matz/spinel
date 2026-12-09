# String.class_eval / Array.class_eval of defs inside a method define the
# methods where the class_eval runs, as for a class of the program's: not
# before the method is called, and a later def of the same name replaces an
# earlier one from that point on. A bare builtin call in such a def is the
# value's own (`def shout = upcase + "!"`). An `undef_method :m` directly
# followed by `def m` in the block is the def alone (Active Support's
# string_inquirer_test.rb restores respond_to_missing? that way).
def first_version
  String.class_eval do
    def shout = upcase + "!"
  end
  p "hi".shout
end

def second_version
  String.class_eval do
    def shout = upcase + "!!"
  end
  p "hi".shout
end

def twice
  String.class_eval do
    def mark = 1
  end
  p "a".mark
  String.class_eval do
    def mark = 2
  end
  p "a".mark
end

def array_defs
  y = Array.class_eval do
    def second = self[1]
    def size_twice = size * 2
  end
  p y, [7, 8, 9].second, [7, 8].size_twice
end

def restore
  String.class_eval do
    undef_method :shout
    def shout = "quiet"
  end
  p "hi".shout
end

p "hi".respond_to?(:shout), [1].respond_to?(:second)
first_version
p "hi".respond_to?(:shout)
second_version
twice
array_defs
restore
x = String.class_eval do
  def top_level = 3
end
p x, "s".top_level
