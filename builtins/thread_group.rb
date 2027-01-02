# ThreadGroup, spliced by the parser when a program names `ThreadGroup` and
# defines none of its own: a group lists the threads added to it while they
# are alive, and a thread added to one group leaves the group it was in. A
# new thread is in the group of the one that made it, the first thread in
# ThreadGroup::Default. webrick's GenericServer#start gathers its request
# threads in one and joins them on shutdown. The runtime's thread holds its
# group (lib/sp_sched.c), so threads adding at once share no list. Fluxpinel
# uses __of for Thread#group. Groups cannot be enclosed.
class ThreadGroup
  module Slot__
    native_func :set, [:any, :any], :void, "sp_Thread_set_group"
    native_func :get, [:any], :any, "sp_Thread_get_group"
  end
  private_constant :Slot__

  # (state of its own, out of reflection's sight, which Marshal refuses as
  # CRuby's does)
  def initialize
    @__sp_native = true
  end

  def add(thread)
    Slot__.set(thread, self)
    self
  end

  def list = Thread.list.select { |t| ThreadGroup.__of(t).equal?(self) }

  def enclosed? = false

  Default = new

  # the group of a thread, which a dead one keeps
  def self.__of(thread) = Slot__.get(thread) || Default
end
