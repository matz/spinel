require_relative "globaldef"
p CEXT_GLOBAL_VALUE
p cext_global_echo(7)
p Kernel.cext_global_echo(8)
class GlobalCaller
  def run
    cext_global_echo(9)
  end
end
p GlobalCaller.new.run
p GlobalCaller.new.respond_to?(:cext_global_echo)
