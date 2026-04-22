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

#define totalBins 20
#define minBlockSize 32 //The min block that includes both the pointers, header, and aligned
#define smallBlockCap 64 //This is the max amount of requests that the small block can take
#define smallBlockSize 32 //Max block size it can be
#define smallHeapSize 4096 //The heap allocation need for the small blocks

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
    //Instead of shortening down the search we need to expand the search into a massive list of blocks
    //to see where the request of the index is marked comapred to the minBlockSize to fill up the bits

    //We make this giant if statement instead of our previous loop because the binary traces we are having issues 
    //with have tight classes so we need to make sure every instance iteration of the request is caught
    if (request <= 32)
    {
        return 0;
    }
    if (request <= 48)
    {
        return 1;
    }
    if (request <= 64)
    {
        return 2;
    }
    if (request <= 80)
    {
        return 3;
    }
    if (request <= 96)
    {
        return 4;
    }
    if (request <= 112)
    {
        return 5;
    }
    if (request <= 128)
    {
        return 6;
    }
    if (request <= 192)
    {
        return 7;
    }
    if (request <= 256)
    {
        return 8;
    }
    if (request <= 320)
    {
        return 9;
    }
    if (request <= 512)
    {
        return 10;
    }
    if (request <= 1024)
    {
        return 11;
    }
    if (request <= 4096)
    {
        return 12;
    }
    if (request <= 16384)
    {
        return 13;
    }
    if (request <= 65536)
    {
        return 14;
    }
    if (request <= 262144)
    {
        return 15;
    }
    if (request <= 524288)
    {
        return 16;
    }
    if (request <= 1048576)
    {
        return 17;
    }
    if (request <= 4194304)
    {
        return 18;
    }

    return totalBins - 1;  //If larger we just get the last one of the total bins
}

//This helper method is responsible for searching the free lists and 
//going through to see if the proper blocks in the list allocation fits at 
//first available block, preventing expanded seraches for larger allocations
static segLists *foundBlock(size_t adjustedSize)
{

    int sizeBlock = binBlockRange(adjustedSize); //Finds the bin range of block than we can use to loop
    //We now want to search the free lists, as need to go through the fits
    //and remove it, split, mark, and return the pointer 
    segLists *matchBlock;
    //through the bins and update to our segLists
    for (int z = sizeBlock; z < totalBins; z++)
    {
        matchBlock = freeLists[z]; //Fills up the foundBlock list with the bytes 
        int searchCount = 0; //This is used to prevent searching through the whole list and just search through 
        //the first 4 blocks of the list to find a match
        //Keeps searching until we find a block where it has to be removed from seg
        while (matchBlock != NULL)
        {
            if (validBits(matchBlock -> bitHeader) >= adjustedSize)
            {
                return matchBlock; //If we found a block that is big enough we return it
            }
            //Otherwise we keep moving through the list of the foundblock and check at the next pos
            //again 
            matchBlock = matchBlock -> nextPos;
            searchCount++;
        }
    }
    return NULL; //If we went through all the bins and found nothing we return null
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

    //Ensure that there is space for the blockRemove is not filled anymore
    assert(blockRemove != NULL);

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
    assert(blocksAdd != NULL); //Verify that the blocks added are filled 
}

//If the block is not found then it could possible overwrite on other allocated chunks, so we 
//need to call this helper method which catches and expands the heap
static segLists *expandHeap(size_t defaultSize)
{

   //Call the mem_sbrk() to initalize the heap space like in mm_init()
   char *newHeap = mem_sbrk(defaultSize);
   if (newHeap == (void*) -1)
   {
        return NULL;
   }

   //Now that we called that we need to rewrite the headers for the heap position
   //that was updated at mm_init() and footers
   segLists *overWriteHead = (segLists * )(newHeap - 8);

   //Get the left footer and check if the left neighbor is free to coalesce with the new heap space
   size_t leftFooter = *((size_t *)((char *)overWriteHead - 8));
   int leftFree = !allocateBits(leftFooter);
   size_t leftSize = validBits(leftFooter);

   //If the left neighbor is free we want to coalesce with it and expand the heap space by 
   //updating the headers and footers of the left neighbor and if its worth mergining to avoid agressive spliting
   if (leftFree && leftSize >= 4096)
   {
        //We need to get the left neighbor to remove it from the list and then update the 
        //headers and footers of the left neighbor to match the new heap space
        segLists *leftNeighbor = (segLists *)((char *)overWriteHead - leftSize);
        removeFoundBlock(leftNeighbor);
        size_t newSize = defaultSize + leftSize;

        //Updating the headers and footers of the left neighbor to match the new heap space
        //that is coalesced with the left neighbor
        leftNeighbor -> bitHeader = createSpace(newSize, 0);
        size_t *newFooter = (size_t *)((char *)leftNeighbor + newSize - 8);
        *newFooter = createSpace(newSize, 0);

        //Then we overWrite at end to match the new heap space that is coalesced with the left neighbor
        size_t *newEnd = (size_t *)((char *)leftNeighbor + newSize);
        *newEnd = createSpace(0, 1);

        //Check if the new end is properly marked as allocated and has 0 valid bits
        assert(validBits(*newEnd) == 0 && allocateBits(*newEnd) == 1);

        //Want to call the addBlocks to expand the list now with the new heap space that is coalesced with the left neighbor
        addBlocks(leftNeighbor);
        return leftNeighbor;
   }

   //Otherwise we just need to write the new heap space as a free block and add it to the list
   else 
   {
        //First we need to write the new heap space as a free block by filling in the header and footer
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

//This method is a helper method that is designed to handle the smaller blocks of allocations 
//that should remove the ability to create fragementation by just preslicing them
static void *smallBlock(void)
{
    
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
    if (matchedBlockSize < minBlockSize)
    {
        matchedBlockSize = minBlockSize;
    }

    //Calling on the foundBlock method that matches or either having to expand the heap
    segLists *ptrBlock = foundBlock(matchedBlockSize);
    
    //If the block is not found then it could possible overwrite on other allocated chunks
    if (ptrBlock == NULL)
    {
        //We need to call this helper method which catches and expands the heap, 
        //we also want to expand the heap by the max of either the matched block size or 4096 bytes (page size) 
        //to prevent having to expand the heap multiple times for larger allocations
        size_t expandSize;
        if (matchedBlockSize > 4096)
        {   
            expandSize = matchedBlockSize;
        }
        else if (matchedBlockSize <= 96)
        {
            expandSize = matchedBlockSize * 4;
        }
        else 
        {
            expandSize = 4096;
        }
        ptrBlock = expandHeap(expandSize);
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
        size_t *splitFoot = (size_t *)((char *)ptrBlock + matchedBlockSize - 8);
        *splitFoot = createSpace(matchedBlockSize, 1);

        //We then do the split on header/footer
        segLists *rewritten = (segLists *)((char *)ptrBlock + matchedBlockSize);
        rewritten -> bitHeader = createSpace(remainderFound, 0); 
        size_t *remFoot = (size_t *)((char *)rewritten + remainderFound - 8);
        *remFoot = createSpace(remainderFound, 0);

        addBlocks(rewritten); //returns the pointer to the proper block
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
    //Case where the pointer is null, so follow project specs and just return and do nothing
    if (ptr == NULL)
    {
        return;
    }

    assert(ptr >= mem_heap_lo() && ptr <= mem_heap_hi()); //Check if the pointer is within the heap bounds

    //Gets the block of the pointer and the size that needs to be freed
    segLists *block = (segLists *)((char *)ptr - 8);

    assert(allocateBits(block->bitHeader) == 1); //Check if the block is actually allocated before freeing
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
        //We need to get the right neighbor to remove it from the list and then update the
        //headers and footers of the block to match the new heap space that is coalesced with the right neighbor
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
        //We need to get the left neighbor to remove it from the list and then update the
        //headers and footers of the left neighbor to match the new heap space that is coalesced with the left neighbor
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
        //We need to get both neighbors to remove it from the list and then update the
        //headers and footers of the left neighbor to match the new heap space that is coalesced with both neighbors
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

    // Adjusted size to include header/footer and align to 16 bytes
    size_t matchedBlockSize = (size + 16 + (ALIGNMENT - 1)) & ~(ALIGNMENT - 1);
    if (matchedBlockSize < minBlockSize) 
    {
        matchedBlockSize = minBlockSize;
    }

    //Get the block of the pointer and the size that needs to be reallocated
    segLists *block = (segLists *)((char *)ptr - 8);
    size_t blockSize = validBits(block -> bitHeader);

    //If the new size is smaller than or equal to the current block size, we can just return the same pointer
    if (matchedBlockSize <= blockSize)
    {
        return ptr;
    }

    //Check the right neighbor to see if we can expand into it without having to allocate a new block
    segLists *rightNeighbor = (segLists *)((char *)block + blockSize);
    int rightFree = !allocateBits(rightNeighbor -> bitHeader);
    size_t rightSize = validBits(rightNeighbor -> bitHeader);

    //If the right neighbor is free and the combined size of the current block and the right neighbor 
    //is enough to accommodate the new size, we can expand into the right neighbor
    if (rightSize == 0 && !rightFree)
    {
        //We need to expand the heap by the difference between the matched block size and the current block size
        size_t extraSize = matchedBlockSize - blockSize;

        //Call mem_sbrk to expand the heap by the extra size needed
        char *expandPtr = mem_sbrk(extraSize);
        if (expandPtr == (void *) -1)
        {
            return NULL; // Failed to expand the heap
        }

        // Update the headers and footers of the block to match the new size after expansion
        block -> bitHeader = createSpace(matchedBlockSize, 1);
        size_t *newFooter = (size_t *)((char *)block + matchedBlockSize - 8);
        *newFooter = createSpace(matchedBlockSize, 1);

        // Update the end of the heap to match the new size after expansion
        size_t *newEnd = (size_t *)((char *)block + matchedBlockSize);
        *newEnd = createSpace(0, 1);

        //Return the same pointer since we were able to expand into the right neighbor without having to allocate a new block
        return ptr;
    }

    //Need to account for a condition where the right neighbor is free but the combined size is 
    //still not enough so now we need to expand heap
    if (rightFree && validBits(rightNeighbor -> bitHeader) > 0 && 
            blockSize + rightSize < matchedBlockSize)
    {
        //We need to get the combined amount and subtract it by the matchedBlock size
        //this gives us the remaining size left that we can compare, befoore then expanding
        //by coalescing with it 
        size_t combinedSize = blockSize + rightSize;
        size_t stillSizeLeft = matchedBlockSize - combinedSize;

        char* extraSize = mem_sbrk(stillSizeLeft);
        if (extraSize != (void*) -1)
        {
            //This is where we can remove that block from the right neighbor
            //and instead update the headers and footers liekwise to match the new space of the 
            //added block
            removeFoundBlock(rightNeighbor);
            block -> bitHeader = createSpace(matchedBlockSize, 1);

            size_t *newBlockFooter = (size_t*)((char*)block + matchedBlockSize -8);
            *newBlockFooter = createSpace(matchedBlockSize, 1);
            //Grows the heap now to cover the gap left
            size_t *newExpansion = (size_t*)((char*)block + matchedBlockSize);
            *newExpansion = createSpace(0, 1);

            return ptr;
        }
    }

    //If the right neighbor is free and the combined size of the current block and the 
    //right neighbor is enough to accommodate the new size, we can expand into the right neighbor by coalescing with it
    if (rightFree && (blockSize + rightSize >= matchedBlockSize))
    {
        //We need to get the right neighbor to remove it from the list and then 
        //update the headers and footers of the block to match the new heap space that is coalesced with the right neighbor
        removeFoundBlock(rightNeighbor);
        size_t combinedSize = blockSize + rightSize;

        block -> bitHeader = createSpace(combinedSize, 1);
        size_t *newFooter = (size_t *) ((char *) block + combinedSize - 8);
        *newFooter = createSpace(combinedSize, 1);

        return ptr;
    }

    void *newPtr = mm_malloc(size); //Allocate a new block of the requested size
    //If the allocation fails, return NULL
    if (newPtr == NULL)
    {
        return NULL; // Allocation failed
    }

    size_t oldSize = blockSize - 16; // Calculate the size of the old block's payload
    size_t copySize;
    //Copy the data from the old block to the new block, 
    // but only up to the minimum of the old size and the new size to prevent overflow
    if (oldSize < size) {
        copySize = oldSize;
    }
    else
    {
        copySize = size;
    }

    memcpy(newPtr, ptr, copySize); // Copy the data from the old block to the new block
    mm_free(ptr); // Free the old block
    return newPtr; // Return the pointer to the newly allocated block
}