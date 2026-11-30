# A begin read as a value inside a method whose own return is another kind,
# beside a yield under rescue: the value is the local, not nil.
def run
  begin
    yield
  rescue => e
    return e
  end
  nil
end

def main
  s = Set[1, 2]
  s = begin; s; end
  run { s.add 5 }
end

p main
