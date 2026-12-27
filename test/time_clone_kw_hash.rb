# A Time's clone with a keyword Hash made at run time, beside a class with its own clone.
class Cloner
  def clone(**o) = 7
end
kw = { freeze: false }
w = Time.at(5)
p w.clone(**kw).to_i, Cloner.new.clone, w.clone(freeze: true, **{}).frozen?
p w.clone(**{ freeze: true }).frozen?, w.freeze.clone(**kw).frozen?, w.clone(**{}).frozen?
