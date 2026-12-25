# A superclass that a method call returns. The block holds a class of its own.
class S < Class.new { p Object; class Nested; end }; end
p 1
