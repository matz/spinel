# A builtin that reopens with an alias of its own method keeps a class_eval
# def where it runs.
class Proc
  alias run call
end

def install
  Proc.class_eval do
    def probe = :early
  end
end

p proc { 2 }.run
p proc { 2 }.respond_to?(:probe)
