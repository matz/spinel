# A class nothing constructs whose nil? or ! answers something other than
# true or false: no object of it is a receiver, so nil? and ! on a value of
# more than one type, and the builtins that ask them (min_by), answer the
# builtin's true or false.
x = [1, nil][1]
p x.nil?
if x.nil? then p :yes end
p [1, nil].map(&:nil?)
p [1, nil].select(&:nil?)
p [1, nil].count(&:nil?)
p [3, 1, 2].min_by { |e| e }
p [3, 1, 2].max_by { |e| e }
p %w[b a].min_by { |e| e }
v = [true, "x"][1]
p !v
p !!v == v
if !v then p 1 else p 2 end

class Unbuilt
  def nil? = :no
  def !
    Object.new
  end
end
