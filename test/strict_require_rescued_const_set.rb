# Rescued missing require alongside literal const_set in an included hook and
# computed public_send calls (compiles cleanly even under --strict-require).
module Llm
  def self.available?
    require "spinel_missing_optional_llm_lib"
    true
  rescue LoadError
    false
  end
end

module Policy
  def self.included(base) = base.const_set(:APR, "result")
end

class PostPolicy
  include Policy
end

class Greeter
  def hello = "hi"
end

class Calc
  def add(a, b) = a + b
end

def probe_second_clause
  tag = :before
  require "spinel_missing_optional_llm_lib"
  [tag, true]
rescue ArgumentError
  [tag, :arg]
rescue LoadError
  [tag, false]
end

def probe_nested_if(flag)
  begin
    if flag
      require "spinel_missing_optional_llm_lib"
    end
    :ok
  rescue LoadError
    :missing
  end
end

puts PostPolicy::APR
p Llm.available?
name = ARGV.first || "hello"
puts Greeter.new.public_send(name)
op = ARGV[1] || "add"
args = [2, 3]
puts Calc.new.public_send(op, 10, 20)
puts Calc.new.public_send(op, *args)
p probe_second_clause
p probe_nested_if(true)
p probe_nested_if(false)
