# A `rescue LoadError` stays where its begin may raise one without a call node of its own.

# a required file whose top level raises it
begin
  require_relative "load_error_rescue_kept_where_it_may_run/raiser"
  p :loaded
rescue LoadError => e
  p [:caught, e.message]
end

# a splat's to_a
class Lazy
  def to_a = raise(LoadError, "to_a")
end
obj = Lazy.new
begin
  [*obj]
rescue LoadError
  p :splat_caught
end

# a local only the dead clause writes reads nil
begin
  true
rescue LoadError
  x = 2
end
p x
