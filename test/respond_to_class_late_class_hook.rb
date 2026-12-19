class R; end
def check
  R.respond_to?(:absent)
end
p check
class Class
  def respond_to_missing?(name, include_private)
    true
  end
end
p check
