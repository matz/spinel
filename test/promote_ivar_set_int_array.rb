# Under --int-overflow=promote, an Array of Integers handed to another
# object's slot through instance_variable_set is the Array the slot then
# holds: the widening promote gives the Integer it was built from reaches
# the slot the store fills.
module Expansion
  def expand(var)
    case var
    when 'FUNCNAME' then (@funcname_stack || []).first
    when 'LINENO' then (@rubish_lineno_stack || []).first
    else nil
    end
  end
end
class ExecutionContext
  include Expansion
  def initialize
    @funcname_stack = []
    @rubish_lineno_stack = []
  end
end
class REPL
  def initialize
    @context = ExecutionContext.new
    @funcname_stack = []
    @rubish_lineno_stack = []
    @lineno = 0
  end
  def run(name)
    @funcname_stack.unshift(name)
    @rubish_lineno_stack.unshift(@lineno)
    @lineno += 1
    sync
    [@context.expand('FUNCNAME'), @context.expand('LINENO')]
  end
  def sync
    @context.instance_variable_set(:@funcname_stack, @funcname_stack)
    @context.instance_variable_set(:@rubish_lineno_stack, @rubish_lineno_stack)
  end
end
r = REPL.new
p r.run("main")
p r.run("f")
class Ctx
  def initialize; @stack = []; end
  def all; @stack; end
end
class Repl2
  def initialize
    @ctx = Ctx.new
    @stack = []
    @lineno = nil
  end
  def line(n)
    @lineno = n if n > 0
    @stack.unshift(@lineno)
    @ctx.instance_variable_set(:@stack, @stack)
    @ctx.all
  end
end
q = Repl2.new
p q.line(0)
p q.line(2)
