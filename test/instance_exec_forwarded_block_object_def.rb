# The value of a top-level def called in a block that a method hands to
# instance_exec. The private method of Row puts the def on Object.
class Row
  private

  def ids(text) = [text]
end

class Example
  def run(&) = instance_exec(&)
end

def ids(list) = list.map { |item| item + 1 }

p(Example.new.run { ids([4]) })
