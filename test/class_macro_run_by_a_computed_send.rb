# spinel: not-cruby -- the macro's define_method of a computed name raises NotImplementedError where it runs
# A send of a name the run picks, on a receiver that may be the class: the
# arm for the macro's name runs the macro, whose define_method of a
# parameter's name cannot be compiled. Any other name the send picks answers.
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Runner
  def run(r, t, *a) = r.public_send(t, *a)
end

p Runner.new.run(3, ARGV.empty? ? :to_s : :attribute)
begin
  Runner.new.run(Todo, ARGV.empty? ? :attribute : :to_s, :body, :text)
rescue NotImplementedError => e
  puts e.message
end
