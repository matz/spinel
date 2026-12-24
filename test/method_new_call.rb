class G; def hi; "G"; end; end
m = G.method(:new)
puts m.call.hi
puts G.method(:new).call.hi
