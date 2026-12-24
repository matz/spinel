class R
  def show = "plain"
  def self.hide
    pr = proc { (new.show rescue "priv") }
    puts pr.call
    private :show
    puts pr.call
  end
end
R.hide
