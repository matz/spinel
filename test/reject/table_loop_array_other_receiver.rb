# A class body's loop over an Array literal whose const_set is on another
# receiver (`Other.const_set`) writes that receiver's constants, which the
# questions the unroll asks of the loop's own module (a constant given a
# value elsewhere) do not cover, so the loop stays as written, which Spinel
# refuses.
module Other; end
module M
  %w[Alpha Beta].each { |n| Other.const_set(n, n.size) }
end
p Other::Alpha, Other::Beta
