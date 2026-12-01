# A class body's attribute loop over a constant the body assigned a literal
# Array of names declares each name, as the loop over the literal itself does,
# and so does one over a constant made from such a table by `map` with `tr`
# (an inputrc's variable names as method names). The tables stay what they
# were: a splat in a `when` and `include?` read them below.
class Config
  VARIABLE_NAMES = %w{completion-ignore-case show-mode-in-prompt history-size}
  VARIABLE_NAME_SYMBOLS = VARIABLE_NAMES.map { |v| :"#{v.tr(?-, ?_)}" }
  VARIABLE_NAME_SYMBOLS.each do |v|
    attr_accessor v
  end
  ATTRS = [:autocompletion, "convert_meta"]
  ATTRS.each { |a| attr_writer a }
  attr_reader :autocompletion, :convert_meta

  def initialize
    @history_size = 500
    @autocompletion = false
  end

  def variable?(name) = VARIABLE_NAME_SYMBOLS.include?(name.to_sym)
  def kind(name)
    case name
    when *VARIABLE_NAMES then :variable
    else :other
    end
  end
end
c = Config.new
c.show_mode_in_prompt = true
c.convert_meta = :meta
p c.history_size, c.show_mode_in_prompt, c.completion_ignore_case, c.autocompletion, c.convert_meta
p c.variable?("history_size"), c.variable?("bell"), c.kind("history-size"), c.kind("x")
p Config.public_instance_methods(false).sort.first(4)

# a class of the program with an `each` of its own (an Enumerable) is not what
# the table's `each` reaches, so the loop above still declares its names
class Ring
  include Enumerable
  def initialize = @items = [1, 2]
  def each(&block) = @items.each(&block)
end
p Ring.new.map { |x| x * 2 }
