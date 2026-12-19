class R; end
def check(s)
  R.respond_to?(s)
end
p check(:new), check(:missing)
class Object
  def respond_to_missing?(name, incl)
    p name
    true
  end
end
p check(:new), check(:missing)
