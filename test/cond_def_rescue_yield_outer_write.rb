# A block a conditional def yields to under its rescue keeps the writes it
# made to an outer local before it raised.
if ARGV.empty?
  def t
    yield
  rescue => e
    e.message
  end
end
n = 0
p t { n += 1; raise "x" }
p n
p t { Integer((n += 1; "x")) }
p n
p t { n += 10; 5 }
p n
s = "a"
p t { s = "b"; raise "y" }
p s
