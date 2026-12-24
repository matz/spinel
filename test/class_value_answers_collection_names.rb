class Plain; end
vals = [{}, [], "s", Plain]
w = vals[ARGV.size + 3]
def t
  p yield
rescue NoMethodError => e
  puts "NoMethodError: #{e.message}"
end
t { w.length }
t { w.first }
t { w.count }
