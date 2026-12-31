class EnsureMid < EnsureBase
  ensure_option :name

  def self.stamp(n)
    define_method(n) { :mid }
  end
end
