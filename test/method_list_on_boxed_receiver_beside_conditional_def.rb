# A list of methods on a boxed receiver is asked of the classes the receiver
# can hold: a def under a run-time condition in a class it never holds does
# not stop the list (ActiveSupport::Subscriber lists a subscriber's
# public_methods so).
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class Unrelated
  def extra = 1 if !$on
end

class Handler
  def render_template(event) = "render #{event}"
end

class Other
  def sql(event) = "sql #{event}"
end

def event_methods(subscriber)
  subscriber.public_methods(false).sort
end

p event_methods(Handler.new)
p event_methods(Other.new)
