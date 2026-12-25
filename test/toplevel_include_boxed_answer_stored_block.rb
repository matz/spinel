# A module included at the top level answers a bare call in a stored block that
# instance_exec runs, where its method answers a boxed value (an Integer or a
# Float from `n + 1`) and the object the block runs on has a method_missing.
module Spec
  class Options
    def self.parse(argv) = new
    def run?(group, line, name) = true
    def copy(other)
      other.each { |name| instance_variable_set(name, 1) }
    end
    def method_missing(name, *args) = super
  end

  class Group
    attr_reader :examples, :after_alls

    def initialize(description, parent, line)
      @examples = []
      @after_alls = []
    end

    def full_description = "group"

    def add_example(description, block)
      @examples << [description, block] if block
    end
  end

  @roots = @stack = []

  def self.current_group = @stack.last
  def self.describe(description, &block) = add_group(description, [], block)

  def self.add_group(description, line, block)
    group = Group.new(description, current_group, @roots)
    @stack.push(group)
    block.call
  end

  def self.run(out = nil, argv = []) = Runner.new(out, Options.parse(argv)).run(@roots)

  class Runner
    def initialize(out, options)
      @options = options
    end

    def run(roots, before_suite = [])
      roots.each { |group| run_group(group, nil, nil) } if run_hooks(before_suite, "before")
    end

    def run_group(group, state, error)
      group.examples.each do |description, block, line, pending|
        next unless @options.run?(group, line, "#{group.full_description} #{description}")
        run_example(group, description, block, pending, state, error)
      end
      run_all_hooks(new_example(group, state), group.after_alls)
    end

    def run_hooks(hooks, name) = true
    def run_all_hooks(example, hooks) = hooks.each { |hook| example.instance_exec(&hook) }
    def new_example(group, state) = Options.new

    def run_example(group, description, block, pending, state, error)
      example = new_example(group, state)
      example.instance_exec(&block)
    end
  end
end

def describe(description, &block) = Spec.describe(description, &block)
def it(description, &block) = Spec.current_group.add_example(description, block)
at_exit { Spec.run }

module Helpers
  def one_more(n) = n + 1
  def listed(n) = [n]
end
include Helpers

describe("a helper") do
  it("answers a number") { puts "one more: #{one_more(1)}" }
  it("answers an Array") { p listed(2) }
  it("answers in an iterator") { [1, 2].each { |n| puts one_more(n) } }
end
