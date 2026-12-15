# Spinel bundled `io/nonblock` -- IO#nonblock?, #nonblock= and #nonblock,
# CRuby's ext/io/nonblock, in Ruby over IO#fcntl and Fcntl's flags. The
# block form #nonblock is written by the compiler around the call's block
# (__nonblock_enter and __nonblock_leave, below).
#
# CRuby 3.0 and later open pipes and sockets non-blocking (its fiber
# scheduler waits on them); spinel's IO reads and writes block, so a pipe
# answers false to #nonblock? until the program sets it, where CRuby answers
# true.
require "fcntl"

class IO
  # Is O_NONBLOCK set on the descriptor?
  def nonblock?
    (fcntl(Fcntl::F_GETFL) & Fcntl::O_NONBLOCK) != 0
  end

  # Sets or clears O_NONBLOCK; answers the argument.
  def nonblock=(nb)
    __nonblock_set(nb ? true : false)
    nb
  end

  # The block form (CRuby: set O_NONBLOCK as +nb+ says, yield, put it back).
  # A call with a block on a value known to be an IO never comes here: the
  # compiler writes __nonblock_enter, the block and __nonblock_leave in its
  # place, as a method of a reopened IO that yields is not supported by AOT
  # compilation yet. What comes here is a call on a value only the run time
  # knows to be an IO.
  def nonblock(nb = true)
    raise NotImplementedError, "IO#nonblock with a block is not supported on a value not known to be an IO: use #nonblock= around the code"
  end

  # Sets O_NONBLOCK as +nb+ says; answers the flags the descriptor had.
  def __nonblock_enter(nb)
    fl = fcntl(Fcntl::F_GETFL)
    __nonblock_set(nb ? true : false)
    fl
  end

  # Puts back the flags __nonblock_enter answered.
  def __nonblock_leave(fl)
    fcntl(Fcntl::F_SETFL, fl) if fcntl(Fcntl::F_GETFL) != fl
    nil
  end

  def __nonblock_set(on)
    fl = fcntl(Fcntl::F_GETFL)
    nf = on ? (fl | Fcntl::O_NONBLOCK) : (fl & ~Fcntl::O_NONBLOCK)
    fcntl(Fcntl::F_SETFL, nf) if nf != fl
    nil
  end
end
