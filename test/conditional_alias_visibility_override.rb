class C
  def read = 1
  public :read
  def self.public(name) = p(name)
  alias saved read if ARGV.empty?
end

p C.public_method_defined?(:saved)

class Reader
  def self.module_function(*names) = p(names)
  def read = 1
  module_function :read
  alias captured read if ARGV.empty?
end
p Reader.public_method_defined?(:captured)
