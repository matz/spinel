# A Bignum converts to the nearest Float, rounded once: folding its limbs
# in one at a time rounded at each and could land a unit in the last place
# off where a lower limb decides the rounding.
p 63062543515638123728353090689061631641906342331286016061.to_f
p 94639405748108946362115670064405990898596423798231387401.to_f
p 44122257372464045473069240630670656362704081057962445791.to_f
p 19003320568927400260693879799807339235072821052084395167.to_f
p (2**1024 - 2**970).to_f, (2**1024 - 2**971).to_f, (-(2**2000)).to_f
p (2**64 + 1).to_f, (2**54 + 3).to_f, (2**80 + 2**27).to_f, (2**80 + 2**27 + 1).to_f
