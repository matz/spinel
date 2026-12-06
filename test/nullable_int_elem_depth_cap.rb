# Verify nullable_int_elem_expr complete-vs-capped memoization: when the first
# arm of a conditional reaches `shared` at the depth cap (cutting off `leaf`'s
# nullable-int Array), the shorter second arm must still revisit `shared` and
# mark the block parameter nullable, matching CRuby.

def leaf
  v = ARGV.size == 0 ? nil : 3
  [1, v]
end
def shared = leaf
def d1 = shared
def d2 = d1
def d3 = d2
def d4 = d3
def d5 = d4
def d6 = d5

(ARGV.size == 99 ? d6 : shared).each { |x| p [x, x.nil?] }
