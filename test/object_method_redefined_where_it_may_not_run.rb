# A program's Object#tap, then a def of it that may not run (a rescue
# clause, a loop's body): every receiver calls the program's method, never
# the builtin's.
class Object
  def tap = :one
  begin
  rescue StandardError
    def tap = :two
  end
end
p (1..2).tap { |x| x }
p 5.tap { |x| x }
p "s".tap { |x| x }
p Object.new.tap { |x| x }

class Object
  def then = :first
  while ARGV.size > 5
    def then = :second
    break
  end
end
p [1].then { |x| x }
p 2.5.then { |x| x }
