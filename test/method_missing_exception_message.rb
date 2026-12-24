class E < StandardError
  def method_missing(n, *a) = "MM:#{n}"
end
e = E.new("boom")
p e.message
p e.backtrace
p e.detailed_message
