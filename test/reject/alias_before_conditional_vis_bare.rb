# spinel: reject-unsupported: a def under a condition only the run time decides
class K
  begin
    private
    def source = 1
    alias pick source
    public
    def pick = 2 unless ARGV.empty?
  end
end
p K.new.pick
