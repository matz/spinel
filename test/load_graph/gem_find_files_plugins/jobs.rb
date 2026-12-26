module App
  class << self
    alias_method :boot_without_jobs, :boot
    def boot = "#{boot_without_jobs}+jobs"
  end
end
