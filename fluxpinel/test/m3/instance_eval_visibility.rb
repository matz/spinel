class Hidden
  private :instance_eval, :instance_exec
  def initialize = @n = 4
  def inside
    n = 6
    p instance_eval("@n + n"), self.instance_eval("n")
    p instance_eval { @n }, instance_exec(3) { |x| @n + x }
    p instance_eval("@n + 1"), instance_eval("__FILE__", "given.rb")
    p instance_eval("__FILE__").include?("instance_eval_visibility.rb")
  end
end
h = Hidden.new
h.inside
p h.respond_to?(:instance_eval)
begin
  h.instance_eval("@n")
rescue NoMethodError => e
  p e.name
end
class Hidden
  public :instance_eval, :instance_exec
end
p h.instance_eval { @n }, h.instance_exec(5) { |x| @n + x }

class Failure < StandardError
  private :instance_eval, :instance_exec
  def inside = [instance_eval { message }, instance_eval("message"), instance_exec { message }]
end
p Failure.new("failure").inside
