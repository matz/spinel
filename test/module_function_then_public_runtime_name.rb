# method_defined? given a name the run decides, of a method its module makes
# public after module_function
module Redir
  def go(x) = "go:#{x}"
  def _loc(x) = "loc:#{x}"
  module_function :_loc
  public :_loc
end
class Base
  include Redir
  def self.names = [:go, :_loc, :nope].map { |n| method_defined?(n) }
end
class Api < Base; end
p Base.new._loc(1), Redir._loc(2)
p Base.names, Api.names
n = ARGV.empty? ? :_loc : :go
p Base.method_defined?(n), Api.method_defined?(n), Redir.method_defined?(n)
p Base.public_method_defined?(n), Base.private_method_defined?(n)
