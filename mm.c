//This file will contain the four methods that we will be working on 
//for p3
//CS 3214
//Spring 2025
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <stdint.h>
#include <stddef.h> 
#include "mm.h"
#include "memlib.h"
#include "config.h"

#define totalBins 15 
#define minBlockSize 32 //The min block that includes both the pointers, header, and aligned

//Defined team name
team_t team = {
    "TPCMBA",
    "Ahmed Joyia", "aj1640",
    "Kylor Chou", "kylorc0624",
};

//Going to define the list we are using, want to use something that is able 
//to handle multiple lists sizes as that will allow for better optimization
typedef struct segLists {
    size_t bitHeader; //encodes the sizes and allocation bit
    struct segLists *prevPos; //the previous position in the list
    struct segLists *nextPos; //the next poistion in the list
} segLists;

//Declearing the array of the segLists with the defined number, around like 15 bytes
//since in doc it says should return 16 byte allignment
static segLists *freeLists[totalBins];
static char *updatedHeap; //Points to the heap position that is searchable now

//Helper function that simplifes the inline caluclation I was doing earlier
//as we need to match the requirment of "always return 16-byte aligned pointers"
//which we can do by taking the bytes at each point in the fence and returning it with allocate
static inline size_t createSpace(size_t bytes, size_t spread)
{
    return bytes | spread;
}

//More helper methods
static inline size_t allocateBits(size_t bits)
{
    //Masking out the lower bits to find the allocated portion to return
    return bits & 0x1;
}

//This method is to get the total sized bits that were created but we 
//mask it down to match and return the valid bits (removing any extra uncessart bits)
static inline size_t validBits(size_t bits)
{
    return bits & ~0xF; //(16 bit masking to match the spec)
}

//This method is used for taking the requested size block and returning
//the array index of the list that holds the block matching that size
static inline int binBlockRange(size_t request)
{
    //We do this to shorten down the searching (instead of having to start in single, massive list of blocks)
    for (int v = 0; v < totalBins - 1; v++)
    {
        //Comparing to see where the request of the index marked is compared to the minBlockSize
        //to fill up the bits
        if (request <= (minBlockSize << v))
        {
            return v;
        }
    }
    return totalBins - 1;  //If larger we just get the last one of the total bins
}

//This helper method is responsible for searching the free lists and 
//going through to see if the proper blocks in the list allocation fits at 
//first available block, preventing expanded seraches for larger allocations
static segLists *foundBlock(size_t adjustedSize)
{
    //We now want to search the free lists, as need to go through the fits
    //and remove it, split, mark, and return the pointer 
    segLists *matchBlock; 

    int sizeBlock = binBlockRange(adjustedSize); //Finds the bin range of block than we can use to loop
    //through the bins and update to our segLists
    for (int z = sizeBlock; z < totalBins; z++)
    {
        matchBlock = freeLists[z]; //Fills up the foundBlock list with the bytes 
        //Keeps searching until we find a block where it has to be removed from seg
        while (matchBlock != NULL)
        {
            //This check is important as it able to exactly check if its the right size
            //for the specific block
            if (validBits(matchBlock -> bitHeader) >= adjustedSize)
            {
                return matchBlock;
            }
            //Otherwise we keep moving through the list of the foundblock and check at the next pos
            //again 
            matchBlock = matchBlock -> nextPos;
        }
    }
    return NULL;
}

//Another helper method as mentioned will remove the block that is found
//so that the mm_malloc doesn't find it and assign a different pointer to it
static void removeFoundBlock(segLists *blockRemove)
{
    int inBin = binBlockRange(validBits(blockRemove -> bitHeader));

    //We need to update all instances of what the block has
    //(i.e that next, prev cases basically)
    if (blockRemove -> prevPos != NULL)
    {
        blockRemove -> prevPos -> nextPos = blockRemove -> nextPos;
    }
    else 
    {
        freeLists[inBin] = blockRemove -> nextPos;
    }

    if (blockRemove -> nextPos != NULL)
    {
        blockRemove -> nextPos -> prevPos = blockRemove -> prevPos;
    }

    //Cleaning up any extra 
    blockRemove -> prevPos = NULL;
    blockRemove -> nextPos = NULL;

}

//Same concept but for adding blocks instead
static void addBlocks(segLists *blocksAdd)
{
    int inBin2 = binBlockRange(validBits(blocksAdd -> bitHeader));

    //Instead of checking at positions now we want to expand
    //the memory of the list
    blocksAdd -> prevPos = NULL;
    blocksAdd -> nextPos = freeLists[inBin2]; //filling up list

    if (freeLists[inBin2] != NULL)
    {
        freeLists[inBin2] -> prevPos = blocksAdd;
    }

    freeLists[inBin2] = blocksAdd;
}

//If the block is not found then it could possible overwrite on other allocated chunks, so we 
//need to call this helper method which catches and expands the heap
static segLists *expandHeap(size_t defaultSize)
{

   //Now we call the mem_sbrk() to initalize the heap space like in mm_init()
   char *newHeap = mem_sbrk(defaultSize);
   if (newHeap == (void*) -1)
   {
        return NULL;
   }

   //Now that we called that we need to rewrite the headers for the heap position
   //that was updated at mm_init() and footers
   segLists *overWriteHead = (segLists * )(newHeap - 8);

   size_t leftFooter = *((size_t *)((char *)overWriteHead - 8));
   int leftFree = !allocateBits(leftFooter);
   size_t leftSize = validBits(leftFooter);

   if (leftFree)
   {
        segLists *leftNeighbor = (segLists *)((char *)overWriteHead - leftSize);
        removeFoundBlock(leftNeighbor);
        size_t newSize = defaultSize + leftSize;

        leftNeighbor -> bitHeader = createSpace(newSize, 0);
        size_t *newFooter = (size_t *)((char *)leftNeighbor + newSize - 8);
        *newFooter = createSpace(newSize, 0);

        size_t *newEnd = (size_t *)((char *)leftNeighbor + newSize);
        *newEnd = createSpace(0, 1);

        addBlocks(leftNeighbor);
        return leftNeighbor;
   }
   else 
   {
        overWriteHead -> bitHeader = createSpace(defaultSize, 0);

        size_t *overWriteFoot = (size_t *)((char *)overWriteHead + defaultSize -8);
        *overWriteFoot = createSpace(defaultSize , 0);

        //Then we overWrite at end 
        size_t *overWriteEnd = (size_t *)((char *)overWriteHead + defaultSize);
        *overWriteEnd = createSpace(0, 1);

        //Want to call the addBlocks to expand the list now
        addBlocks(overWriteHead);

        return overWriteHead; //returns the free block of the newHeap
    }
}

//This method is performs all the proper initalizations like allocating the heap
//for both the malloc and calloc calls
int mm_init(void)
{
    //First we got to reset any of the current list heads to null
    for (int ii = 0; ii < totalBins; ii++)
    {
        freeLists[ii] = NULL;
    }

    //Need to initalize the heap space using the mem_sbrk()
    //so that after we can set up the blocks at the start and end of the heap
    char *blockStart = mem_sbrk(32);
    if (blockStart == NULL || blockStart == (void*) -1)
    {
        return -1;
    }

    
    //We do that by using fence blocks mentioned in the doc, so we allocate a tiny heap
    //region and mark the very start and very end as permenately allocated (removing edge cases)
    //Will use the helper method of the allocate to match the fence structure of the header, leftFence, space, rightFence, and end
    *(size_t* ) blockStart = 0;

    
    //Starting at the header allocation where we need to fill in the 8 bytes
    size_t *headerFence = (size_t *) ((char *) blockStart + 8);
    *headerFence = createSpace(16, 1);

    //Allocating the pointers at the start then (we do +16) to pass the header allocation that is already filled
    size_t *leftFence = (size_t *) ((char *)blockStart + 16);
    *leftFence = createSpace(16, 1); 

    //And for the right fence we do + 16 which matches the allocator due to the blockstart being 32 bits
    //(reaching the end of allocation)
    size_t *rightFence = (size_t *) ((char *)blockStart + 24);
    *rightFence = createSpace(0, 1);

    //Points the byte to the proper heap position after allocation of the right fence
    updatedHeap = blockStart + 24;

    return 0;
}

//This method is responisble for returning a pointer to an allocated block at the
//least size bytes (should lie within heap region and not overlap)
void *mm_malloc(size_t size)
{
    //First we want to adjust the size, to match how much space we actually are 
    //gonna need to carve out the heap while match the 16-bit requirement
    size_t matchedBlockSize;

    //inital check and adjusted size decleration
    if (size == 0)
    {
        return NULL;
    }

    //Expand and adjust the matchedsize to meet the 16 and include the header/footer
    matchedBlockSize = (size + 16 + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1);

    //Calling on the foundBlock method that matches or either having to expand the heap
    segLists *ptrBlock = foundBlock(matchedBlockSize);
    if (ptrBlock == NULL)
    {
        ptrBlock = expandHeap(matchedBlockSize);
        //No memory left
        if (ptrBlock == NULL)
        {
            return NULL;
        }
    }

    //Once its found we need to return it, so we call upon 
    //removeFoundBlock method to remove it from the pool so it can be returned
    removeFoundBlock(ptrBlock);

    //But if the block is found to be to high after removal we got to split it 
    size_t largeBlock = validBits(ptrBlock -> bitHeader);
    size_t remainderFound = largeBlock - matchedBlockSize; //remainder result of split

    if (remainderFound >= minBlockSize)
    {
        //Once again we need to reapply headers and footers like in the expandHeap method
        ptrBlock -> bitHeader = createSpace(matchedBlockSize, 1);
        size_t *splitHeads = (size_t *)((char *)ptrBlock + matchedBlockSize - 8);
        *splitHeads = createSpace(matchedBlockSize, 1);

        //Once that is allocated with the space we can actually rewrite them
        segLists *rewritten = (segLists *)((char *) ptrBlock + matchedBlockSize);
        rewritten -> bitHeader = createSpace(remainderFound, 0); //the remainder size

        //We then do the split on header/footer
        size_t *splitFoot = (size_t *) ((char *) rewritten + remainderFound - 8);
        *splitFoot = createSpace(remainderFound, 0);
        addBlocks(rewritten);   
    }
    else 
    {
        //otherwise we don't need to break it and can just use the whole block of the matched
        //and just do the instant split
        ptrBlock -> bitHeader = createSpace(largeBlock, 1);
        size_t *instantSplit = (size_t *)((char*) ptrBlock + largeBlock - 8);
        *instantSplit = createSpace(largeBlock, 1);
    }

    return (void *) ((char* )ptrBlock + 8); //returns the pointer to the proper block
}

void mm_free(void *ptr)
{
    if (ptr == NULL)
    {
        return;
    }

    //Gets the block of the pointer and the size that needs to be freed
    segLists *block = (segLists *)((char *)ptr - 8);
    size_t blockSize = validBits(block -> bitHeader);

    //Get the footer and the size of the left neighbor
    size_t leftFooter = *((size_t *)((char *)block - 8));
    size_t leftSize = validBits(leftFooter);

    //Gets the neighbors of the block to check later for coalescing
    segLists *rightNeighbor = (segLists *)((char *)block + validBits(block->bitHeader));
    segLists *leftNeighbor = (segLists *)((char *)block - leftSize);

    //Free the block by setting the allocated bit to 0
    block->bitHeader = createSpace(blockSize, 0);
    size_t *blockFooter = (size_t *)((char *)block + blockSize - 8);
    *blockFooter = createSpace(blockSize, 0);

    //Check if the right and left neighbors are free to coalesce
    int rightFree = !allocateBits(rightNeighbor -> bitHeader) &&
        validBits(rightNeighbor -> bitHeader) >= minBlockSize;
    int leftFree = !allocateBits(leftFooter) &&
        leftSize >= minBlockSize;

    //No coalescing since both neightbors are allocated, so the block is just added to the free list
    if (!rightFree && !leftFree)
    {
        addBlocks(block);
    }

    //Coalesce with the right neighbor since it is free
    else if (rightFree && !leftFree)
    {
        removeFoundBlock(rightNeighbor);
        size_t newSize = blockSize + validBits(rightNeighbor -> bitHeader);
        block -> bitHeader = createSpace(newSize, 0);
        size_t *newFooter = (size_t *)((char *)block + newSize - 8);
        *newFooter = createSpace(newSize, 0);
        addBlocks(block);
    }

    //Coalesce with the left neighbor since it is free
    else if (!rightFree && leftFree)
    {
        removeFoundBlock(leftNeighbor);
        size_t newSize = blockSize + leftSize;
        leftNeighbor -> bitHeader = createSpace(newSize, 0);
        size_t *newFooter = (size_t *)((char *)leftNeighbor + newSize - 8);
        *newFooter = createSpace(newSize, 0);
        addBlocks(leftNeighbor);
    }

    //Coalesce with both neighbors since they are free
    else
    {
        removeFoundBlock(rightNeighbor);
        removeFoundBlock(leftNeighbor);
        size_t newSize = blockSize + leftSize + validBits(rightNeighbor -> bitHeader);
        leftNeighbor -> bitHeader = createSpace(newSize, 0);
        size_t *newFooter = (size_t *)((char *)leftNeighbor + newSize - 8);
        *newFooter = createSpace(newSize, 0);
        addBlocks(leftNeighbor);

    }
}

void *mm_realloc(void *ptr, size_t size)
{
    //Case where the pointer is null, so follow project specs and treat it as a malloc call
    if (ptr == NULL)
    {
        return mm_malloc(size);
    }

    //Case where the size is 0, so follow project specs and treat it as a free call
    if (size == 0)
    {
        mm_free(ptr);
        return NULL;
    }

    //Get the block of the pointer and the size that needs to be reallocated
    segLists *block = (segLists *)((char *)ptr - 8);
    size_t blockSize = validBits(block -> bitHeader);

    size_t matchedBlockSize = (size + 16 + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1);

    //If the new size is smaller than or equal to the current block size, we can just return the same pointer
    if (matchedBlockSize <= blockSize)
    {
        return ptr;
    }

    segLists *rightNeighbor = (segLists *)((char *)block + blockSize);
    int rightFree = !allocateBits(rightNeighbor -> bitHeader);
    size_t rightSize = validBits(rightNeighbor -> bitHeader);

    if (rightFree && (blockSize + rightSize) >= matchedBlockSize)
    {
        removeFoundBlock(rightNeighbor);
        size_t combinedSize = blockSize + rightSize;
        size_t remainderSize = combinedSize - matchedBlockSize;

        if (remainderSize >= minBlockSize)
        {
            block -> bitHeader = createSpace(matchedBlockSize, 1);
            size_t *splitHeads = (size_t *)((char *)block + matchedBlockSize - 8);
            *splitHeads = createSpace(matchedBlockSize, 1);

            segLists *rewritten = (segLists *)((char *) block + matchedBlockSize);
            rewritten -> bitHeader = createSpace(remainderSize, 0);

            size_t *splitFoot = (size_t *) ((char *) rewritten + remainderSize - 8);
            *splitFoot = createSpace(remainderSize, 0);

            addBlocks(rewritten);
        }
        else
        {
            block -> bitHeader = createSpace(combinedSize, 1);
            size_t *instantSplit = (size_t *)((char*) block + combinedSize - 8);
            *instantSplit = createSpace(combinedSize, 1);
        }

        return ptr;
    }

    if (rightSize == 0 && !rightFree)
    {
        size_t extraSize = matchedBlockSize - blockSize;

        char *expansion = mem_sbrk(extraSize);
        if (expansion == (void*) -1)
        {
            return NULL;
        }

        block -> bitHeader = createSpace(matchedBlockSize, 1);
        size_t *newFooter = (size_t *)((char *)block + matchedBlockSize - 8);
        *newFooter = createSpace(matchedBlockSize, 1);

        size_t *newEnd = (size_t *)((char *)block + matchedBlockSize);
        *newEnd = createSpace(0, 1);

        return ptr;
    }

    void *newPtr = mm_malloc(size); //Allocate a new block of the requested size
    if (newPtr == NULL)
    {
        return NULL; // Allocation failed
    }

    size_t oldSize = blockSize - 16; // Calculate the size of the old block's payload
    size_t copySize;
    if (oldSize< size) {
        copySize = oldSize;
    }
    else
    {
        copySize = size;
    }

    memcpy(newPtr, ptr, copySize);
    mm_free(ptr); // Free the old block
    return newPtr; // Return the pointer to the newly allocated block
}