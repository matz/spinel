# A nested argument can replace the source local after the receiver
# was held. Reusing an override slot must not recover the old handle.
def join_on(receiver, extra)
  receiver << extra
end

s = +"a"
before = s
join_on(s, join_on(s = +"b", "c"))
p before, s, before.equal?(s)
join_on(s, (before.replace("x"); before))
p before, s
