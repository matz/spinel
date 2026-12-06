# Keep the primitive behind a Ruby method so prepended _fork hooks can call
# super. Kernel#fork interprets the final hook result after it returns.
module Process
  def self._fork
    Process.__sp_fork_pid
  end

  def self.__sp_kernel_fork(&block)
    Process.__sp_fork_result(Process._fork, block)
  end
  private_class_method :__sp_kernel_fork
end
