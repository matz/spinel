# a macro reads a constant in a loop it leaves to the run, beside a method it names
class Command
  @table = {}
  class << self
    attr_reader :table
    def command(name, *aliases)
      define_method("cmd_#{name}") { |arg| "#{name} #{arg}" }
      [name, *aliases].each { |n| Command.table[n.to_s] = "cmd_#{name}" }
    end
  end
  command(:write, :w)
  command(:quit, :q)
  def run(n, a = nil) = send(Command.table.fetch(n), a)
end
c = Command.new
p c.run("w"), c.run("q"), c.run("write", "x")
p Command.table

# kept in a lambda, which runs after the class is made
class Hooks
  ALL = []
  class << self
    def on(*names)
      k = names.size
      ALL << -> { [k, ALL.size, Hooks::ALL.size] }
      define_method("on_#{names.first}") { k }
    end
  end
  on :a, :b
  on :c
end
p Hooks.new.on_a, Hooks.new.on_c, Hooks::ALL.map(&:call)
