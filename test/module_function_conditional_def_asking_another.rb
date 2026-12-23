# module_function over a def chosen by `defined?` of another constant's
# method of the same name.
module Lib
end

module SU
  if defined?(NoSuchLib.compare)
    def compare(a, b) = :native
  else
    def compare(a, b) = a == b
  end
  module_function :compare

  if defined?(Lib.digest)
    def digest(a) = :native
  else
    def digest(a) = a.size
  end
  module_function :digest
end

module Bare
  module_function

  if defined?(Lib::Missing.join)
    def join = :native
  else
    def join = "ruby"
  end
end

p SU.compare("x", "y"), SU.compare("x", "x")
p SU.digest("abc"), Bare.join

class Client
  include SU

  def same? = compare(1, 1)
end

p Client.new.same?
