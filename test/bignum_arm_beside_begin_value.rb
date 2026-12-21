# A method whose value is a Bignum in one arm and a begin with an ensure
# or a rescue in the other answers the begin's Integer as itself.
def bab_f(x)
  x == 1 ? 9223372036854775808 : begin; 3; ensure; nil; end
end
p bab_f(1)
p bab_f(2)
def bab_g(x)
  if x == 1 then 9223372036854775808 else begin; 3; rescue; 4; end end
end
p bab_g(1)
p bab_g(2)
def bab_h(x)
  if x == 1
    2**70
  else
    begin
      Integer(x.to_s) + 1
    rescue ArgumentError
      -1
    ensure
      nil
    end
  end
end
p bab_h(1)
p bab_h(41)
p bab_h(2) + bab_h(1)
