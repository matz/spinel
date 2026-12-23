# A send with a block to a method_missing that yields, nested so the block
# sends again: each level shares the hook's call, and the nesting compiles
# and answers at any depth.
class Slate
  def method_missing(sym, *)
    yield if sym != :leaf
  end
end
def call_named(t, name, &block) = t.send(name, &block)
s = Slate.new
call_named(s, :n1) do
  call_named(s, :n2) do
    call_named(s, :n3) do
      call_named(s, :n4) do
        call_named(s, :n5) do
          call_named(s, :n6) do
            call_named(s, :leaf)
          end
        end
      end
    end
  end
end
p :ok

def call_held(t, name, &block) = ("emi".dup; t).send(name, &block)
call_held(s, :m1) do
  call_held(s, :m2) do
    call_held(s, :m3) do
      call_held(s, :leaf)
    end
  end
end
p :held
