The main problem we face is that in the up/down-sweep multiple threads
of a warp hit the same bank, which hurts performance (bank conflicts).
The idea behind the fix is to add one padding element after every 32
elements, so that the threads of a warp access different banks.
OFFSET(A) = A + (A >> 5)
Every shared memory access goes through OFFSET, and the shared array 
is enlarged by 2N/32 elements for the padding.