# Capturing a missing method must still fail with more than 32
# classes that answer it. The call site only captures the Method.
class Owner
  def badge = 1
end
class C1 < Owner; end; class C2 < Owner; end; class C3 < Owner; end; class C4 < Owner; end
class C5 < Owner; end; class C6 < Owner; end; class C7 < Owner; end; class C8 < Owner; end
class C9 < Owner; end; class C10 < Owner; end; class C11 < Owner; end; class C12 < Owner; end
class C13 < Owner; end; class C14 < Owner; end; class C15 < Owner; end; class C16 < Owner; end
class C17 < Owner; end; class C18 < Owner; end; class C19 < Owner; end; class C20 < Owner; end
class C21 < Owner; end; class C22 < Owner; end; class C23 < Owner; end; class C24 < Owner; end
class C25 < Owner; end; class C26 < Owner; end; class C27 < Owner; end; class C28 < Owner; end
class C29 < Owner; end; class C30 < Owner; end; class C31 < Owner; end; class C32 < Owner; end
class Missing; end

def capture(x)
  x.method(:badge)
  puts :captured
rescue NameError
  puts :missing
end
capture(C32.new)
capture(Missing.new)
capture(1)
