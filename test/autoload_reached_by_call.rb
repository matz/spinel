# A top-level call to a method whose body reads the constant, directly or
# through another method it calls: the file loads before that call, after
# the statements in between.
autoload :ArbcTool, File.join(__dir__, "autoload_reached_by_call", "tool")

def arbc_direct = ArbcTool.new.name
def arbc_inner(n) = ArbcTool.twice(n)
def arbc_outer(n) = arbc_inner(n) + 1

class ArbcUser
  def initialize = @tool = ArbcTool.new
  def name = @tool.name
end

$arbc = "set before the load"
puts "defined"
puts arbc_direct
p arbc_outer(4)
p ArbcUser.new.name
