# spinel: reject-lazy: a lazy chain held in an instance, class or global variable or a constant
# A method that answers a lazy chain has it compiled into the call that forces
# it, but not one with a `return` in a block, which is the method's: carried
# along, it ended the program where CRuby raises LocalJumpError.
def l = (4..6).lazy.map { |x| return 5 }
begin
  p l.to_a
rescue LocalJumpError => e
  p e.class
end
