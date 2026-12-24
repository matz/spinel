class R
  def show = "plain"
  def self.hide
    private :show
    define_method(:other) { show }
  end
end
R.hide
puts R.new.other
puts((R.new.show rescue "priv"))
