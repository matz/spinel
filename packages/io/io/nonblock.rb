# Spinel bundled `io/nonblock` -- IO#nonblock? and #nonblock=, CRuby's
# ext/io/nonblock, in Ruby over IO#fcntl and Fcntl's flags. The block form
# #nonblock raises NotImplementedError (below).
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

  # The block form (CRuby: set O_NONBLOCK as +nb+ says, yield, put it back)
  # raises NotImplementedError: a method of a reopened IO that yields is not
  # supported by AOT compilation yet. Set and restore it with #nonblock=.
  def nonblock(nb = true)
    raise NotImplementedError, "IO#nonblock with a block is not supported: use #nonblock= around the code"
  end

  def __nonblock_set(on)
    fl = fcntl(Fcntl::F_GETFL)
    nf = on ? (fl | Fcntl::O_NONBLOCK) : (fl & ~Fcntl::O_NONBLOCK)
    fcntl(Fcntl::F_SETFL, nf) if nf != fl
    nil
  end
end
