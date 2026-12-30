# respond_to? on a rescued exception uses the exception's respond_to_missing?
# when an unrelated class has an unapplied conditional respond_to_missing?.
class Unrelated
  begin
    raise "skip" if ARGV.size == 9
    def respond_to_missing?(m, inc = false) = true
  rescue RuntimeError
  end
end

class MyErr < StandardError
  def respond_to_missing?(m, inc = false)
    m == :magic || (inc && m == :secret)
  end
end

def probe(name, all)
  raise MyErr, "boom"
rescue => e
  e.respond_to?(name, all)
end

p probe(:magic, false)
p probe(:secret, false)
p probe(:secret, true)
p probe(:message, false)
p probe(:initialize, true)
p probe(:nope, true)
