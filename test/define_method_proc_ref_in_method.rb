# define_method in a method body, under a condition, with `&` of the Proc
# the method is given: the method runs the Proc, and a `private` naming it
# applies once the define_method has run.
class Layouts
  def self.layout(body)
    if body.is_a?(Proc)
      define_method :layout_from_proc, &body
      private :layout_from_proc
    end
    body
  end
  def show = layout_from_proc
end
Layouts.layout(proc { "called" })
p Layouts.new.show
