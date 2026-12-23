class R
  def show = "plain"
  def self.hide
    puts new.public_send(:show)
    private :show
    puts((new.public_send(:show) rescue "priv"))
  end
end
R.hide
