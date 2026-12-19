class R; end
def check
  R.new.respond_to?(:hey)
end
p check
class R
  def respond_to_missing?(name, priv)
    true
  end
end
p check
